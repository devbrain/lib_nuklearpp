# The tutorial's programs (docs/tutorial): one per chapter, examples/tutorial/NN_name.cc -> target tutorial_NN_name.
# Chapter 1 writes its loop by hand; the others derive from examples::app (common/example_app.hh), the same loop
# packaged with the repository's screenshot and input-script helpers.
file(GLOB _nkx_tutorial_steps CONFIGURE_DEPENDS ${CMAKE_CURRENT_LIST_DIR}/[0-9][0-9]_*.cc)
foreach (_step IN LISTS _nkx_tutorial_steps)
    get_filename_component(_name ${_step} NAME_WE)
    nuklearpp_add_example(tutorial_${_name} ${_step})
    target_compile_definitions(tutorial_${_name} PRIVATE NKX_TUTORIAL_SCREENSHOTS)
endforeach ()
