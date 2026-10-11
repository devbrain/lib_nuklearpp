# Chapter 15: MDI
# Three documents cascaded, the Window menu open: its commands, then the children's list (the active one checked)
shot tutorial_15_mdi 15-window-menu "click 93 47; wait 2"
# Untitled 1 minimized to an icon at the area's bottom, the other two cascaded again with Shift+F5
shot tutorial_15_mdi 15-icon "move 530 77; wait 2; click 530 77; wait 3; key Shift+F5; wait 3; move 700 300; wait 2"
# Untitled 2 maximized: it fills the area, its controls move into the menu bar, its title into the frame's
shot tutorial_15_mdi 15-maximized "move 580 105; wait 2; click 580 105; wait 3" 0 0 800 200
