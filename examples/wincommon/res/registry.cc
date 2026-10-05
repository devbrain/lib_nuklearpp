/**
 * @file registry.cc
 * @brief Windows 95's registry files
 */

#include "wincommon/res/registry.hh"

#include "wincommon/res/ini_file.hh" // equal_ignoring_case

#include <fstream>
#include <iterator>
#include <span>

namespace wincommon::res {
    namespace {
        [[nodiscard]] std::uint16_t u16(std::span<const std::uint8_t> d, std::size_t at) {
            return at + 2 <= d.size() ? static_cast<std::uint16_t>(d[at] | (d[at + 1] << 8)) : 0;
        }
        [[nodiscard]] std::uint32_t u32(std::span<const std::uint8_t> d, std::size_t at) {
            return at + 4 <= d.size() ? static_cast<std::uint32_t>(u16(d, at) | (u16(d, at + 2) << 16)) : 0;
        }

        constexpr std::uint32_t none = 0xFFFFFFFF;
        constexpr std::size_t rgkn = 0x20;   ///< the key tree; its offsets count from here
        constexpr std::size_t node_size = 0x1C;
        constexpr std::size_t record_header = 0x14;
    }

    nkx::expected<registry, std::string> registry::load(const std::filesystem::path& path, code_page cp) {
        std::ifstream in(path, std::ios::binary);
        if (!in) {
            return nkx::make_unexpected("can't open " + path.string());
        }
        const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        const std::span<const std::uint8_t> d(bytes);
        if (d.size() < 0x40 || std::string_view(reinterpret_cast<const char*>(d.data()), 4) != "CREG" ||
            std::string_view(reinterpret_cast<const char*>(d.data() + rgkn), 4) != "RGKN") {
            return nkx::make_unexpected(path.filename().string() + ": not a Windows 95 registry file");
        }
        // The data blocks: a key's record is found by its number and its block's
        struct block {
            std::size_t at;
            std::size_t size;
        };
        std::vector<block> blocks;
        std::size_t at = u32(d, 8);
        const std::uint16_t count = u16(d, 0x10);
        for (std::uint16_t i = 0; i < count && at + 0x20 <= d.size(); ++i) {
            const std::size_t size = u32(d, at + 4);
            if (std::string_view(reinterpret_cast<const char*>(d.data() + at), 4) != "RGDB" || size < 0x20) {
                return nkx::make_unexpected(path.filename().string() + ": a damaged data block");
            }
            blocks.push_back({at, size});
            at += size;
        }
        registry r;
        r.m_cp = cp;
        const auto record = [&](std::uint16_t number, std::uint16_t in_block, node& out) {
            if (in_block >= blocks.size()) {
                return;
            }
            const block& b = blocks[in_block];
            std::size_t p = b.at + 0x20;
            while (p + record_header <= b.at + b.size && p + record_header <= d.size()) {
                const std::uint32_t next = u32(d, p);
                if (u16(d, p + 4) == number && u16(d, p + 6) == in_block) {
                    const std::uint16_t name_length = u16(d, p + 12);
                    const std::uint16_t value_count = u16(d, p + 14);
                    std::size_t q = p + record_header;
                    out.name = ansi_to_utf8(std::string_view(reinterpret_cast<const char*>(d.data() + q), name_length), cp);
                    q += name_length;
                    for (std::uint16_t v = 0; v < value_count && q + 12 <= d.size(); ++v) {
                        const std::uint32_t type = u32(d, q);
                        const std::uint16_t value_name = u16(d, q + 8);
                        const std::uint16_t data_length = u16(d, q + 10);
                        q += 12;
                        if (q + value_name + data_length > d.size()) {
                            break;
                        }
                        value val;
                        val.type = type;
                        val.name = ansi_to_utf8(std::string_view(reinterpret_cast<const char*>(d.data() + q), value_name), cp);
                        val.data.assign(d.begin() + static_cast<std::ptrdiff_t>(q + value_name),
                                        d.begin() + static_cast<std::ptrdiff_t>(q + value_name + data_length));
                        q += value_name + data_length;
                        out.values.push_back(std::move(val));
                    }
                    return;
                }
                if (next == 0) {
                    return;
                }
                p += next;
            }
        };
        // The tree, depth first; a node's offsets: parent, first child, next sibling (from the tree's start)
        r.m_nodes.push_back({});
        struct pending {
            std::uint32_t offset;
            std::size_t parent;
        };
        std::vector<pending> todo{{u32(d, rgkn + 8), none}};
        std::size_t guard = 0;
        while (!todo.empty() && ++guard < 1000000) {
            const pending p = todo.back();
            todo.pop_back();
            if (p.offset == none || rgkn + p.offset + node_size > d.size()) {
                continue;
            }
            const std::size_t n = rgkn + p.offset;
            const std::uint32_t child = u32(d, n + 16);
            const std::uint32_t next = u32(d, n + 20);
            const std::uint16_t number = u16(d, n + 24);
            const std::uint16_t in_block = u16(d, n + 26);
            std::size_t self = 0;
            if (p.parent != none) {
                self = r.m_nodes.size();
                r.m_nodes.push_back({});
                if (number != 0xFFFF) {
                    record(number, in_block, r.m_nodes[self]);
                }
                r.m_nodes[p.parent].children.push_back(self);
            }
            if (next != none && p.parent != none) {
                todo.push_back({next, p.parent});
            }
            if (child != none) {
                todo.push_back({child, self});
            }
        }
        return r;
    }

    const registry::node* registry::find(std::string_view path) const {
        if (m_nodes.empty()) {
            return nullptr;
        }
        // USER.DAT's root has one key, ".Default": paths start under it
        const node* at = &m_nodes[0];
        if (at->children.size() == 1) {
            at = &m_nodes[at->children.front()];
        }
        while (!path.empty()) {
            const std::size_t slash = path.find('\\');
            const std::string_view part = path.substr(0, slash);
            path = slash == std::string_view::npos ? std::string_view{} : path.substr(slash + 1);
            if (part.empty()) {
                continue;
            }
            const node* found = nullptr;
            for (const std::size_t c : at->children) {
                if (equal_ignoring_case(m_nodes[c].name, part)) {
                    found = &m_nodes[c];
                    break;
                }
            }
            if (found == nullptr) {
                return nullptr;
            }
            at = found;
        }
        return at;
    }

    std::vector<registry::value> registry::values(std::string_view path) const {
        const node* n = find(path);
        return n != nullptr ? n->values : std::vector<value>{};
    }

    std::vector<std::string> registry::subkeys(std::string_view path) const {
        std::vector<std::string> out;
        if (const node* n = find(path)) {
            for (const std::size_t c : n->children) {
                out.push_back(m_nodes[c].name);
            }
        }
        return out;
    }

    bool registry::has_key(std::string_view path) const {
        return find(path) != nullptr;
    }

    std::optional<std::string> registry::string(std::string_view path, std::string_view name) const {
        const node* n = find(path);
        if (n == nullptr) {
            return std::nullopt;
        }
        for (const value& v : n->values) {
            if (equal_ignoring_case(v.name, name) && v.type == 1) {
                std::string_view raw(reinterpret_cast<const char*>(v.data.data()), v.data.size());
                if (const std::size_t nul = raw.find('\0'); nul != std::string_view::npos) {
                    raw = raw.substr(0, nul);
                }
                return ansi_to_utf8(raw, m_cp);
            }
        }
        return std::nullopt;
    }

    std::optional<std::uint32_t> registry::dword(std::string_view path, std::string_view name) const {
        const node* n = find(path);
        if (n == nullptr) {
            return std::nullopt;
        }
        for (const value& v : n->values) {
            if (equal_ignoring_case(v.name, name) && v.data.size() == 4) {
                return u32(v.data, 0);
            }
        }
        return std::nullopt;
    }
}
