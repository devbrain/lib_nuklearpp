# Chapter 16: a notepad
# A line typed (the title gets its star), the Edit menu open
shot tutorial_16_notepad 16-notepad "type Shopping: eggs, milk, bread; wait 2; click 72 34; wait 2"
# File > New with changes: the "save changes?" question
shot tutorial_16_notepad 16-save-changes "type Shopping: eggs, milk, bread; wait 2; key Ctrl+N; wait 3" 150 180 460 160
# Yes, and the text has no file yet: Save As, a name typed. The selector opens in the current directory: a small
# one made for the picture
(
    build="$(cd "$build" && pwd)"
    mkdir -p "$tmp/notes/recipes"
    printf 'Dear Ada,\n' > "$tmp/notes/letter.txt"
    printf 'Call the plumber\n' > "$tmp/notes/todo.txt"
    cd "$tmp/notes"
    shot tutorial_16_notepad 16-save-as "type Shopping: eggs, milk, bread; wait 2; key Ctrl+N; wait 3; key Enter; wait 3; type shopping.txt; wait 2" 98 48 564 424
)
