# The widget gallery: one window per file; the overview has a directory, with one file per tab and per section

nuklearpp_add_example(example_nuklear_gallery
    gallery/main.cc
    gallery/windows.hh
    gallery/media.hh
    gallery/media.cc
    gallery/canvas.hh
    gallery/canvas.cc
    gallery/calculator.hh
    gallery/calculator.cc
    gallery/extended.hh
    gallery/button_demo.cc
    gallery/basic_demo.cc
    gallery/file_browser.hh
    gallery/file_browser.cc
    gallery/fonts.hh
    gallery/fonts.cc
    gallery/node_editor.hh
    gallery/node_editor.cc
    gallery/toolkit.hh
    gallery/toolkit.cc

    gallery/overview/overview.hh
    gallery/overview/overview.cc
    gallery/overview/common.hh
    gallery/overview/tabs.hh
    gallery/overview/menubar.cc
    gallery/overview/window_tab.cc
    gallery/overview/chart_tab.cc
    gallery/overview/popup_tab.cc
    gallery/overview/input_tab.cc

    gallery/overview/widgets/widgets.hh
    gallery/overview/widgets/widgets.cc
    gallery/overview/widgets/text.cc
    gallery/overview/widgets/button.cc
    gallery/overview/widgets/basic.cc
    gallery/overview/widgets/inactive.cc
    gallery/overview/widgets/selectable.cc
    gallery/overview/widgets/combo.cc
    gallery/overview/widgets/input.cc
    gallery/overview/widgets/rule.cc

    gallery/overview/layout/layout.hh
    gallery/overview/layout/layout.cc
    gallery/overview/layout/widget.cc
    gallery/overview/layout/group.cc
    gallery/overview/layout/tree.cc
    gallery/overview/layout/notebook.cc
    gallery/overview/layout/simple.cc
    gallery/overview/layout/complex.cc
    gallery/overview/layout/splitter.cc
    gallery/overview/layout/list_view.cc
)
target_include_directories(example_nuklear_gallery PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/gallery)

# The icons and images of Nuklear's own examples (example/icon, example/images), loaded at run time
target_compile_definitions(example_nuklear_gallery PRIVATE
    NUKLEARPP_NUKLEAR_EXAMPLE_DIR="${nuklear_SOURCE_DIR}/example")

# onyx_font's test fonts (TTF, Windows FON/FNT) for the Fonts window, read where the fetch put them
FetchContent_GetProperties(onyx_font SOURCE_DIR _nuklearpp_onyx_font_dir)
if (_nuklearpp_onyx_font_dir)
    target_compile_definitions(example_nuklear_gallery PRIVATE
        NUKLEARPP_ONYX_FONT_TESTDATA_DIR="${_nuklearpp_onyx_font_dir}/test/testdata")
endif ()
