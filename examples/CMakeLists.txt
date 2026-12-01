# 示例源码分类存放，发布仍保持原站点 URL 与相对 JS 路径。
function(gamekit_copy_example group)
    foreach(file IN LISTS ARGN)
        configure_file("${CMAKE_CURRENT_SOURCE_DIR}/${group}/threejs/${file}"
                       "${GAMEKIT_WEB_SITE_DIR}/${file}" COPYONLY)
    endforeach()
endfunction()
gamekit_copy_example(character index.html main.js)
gamekit_copy_example(inventory inventory.html inventory-page.js)
gamekit_copy_example(equipment equipment.html equipment-page.js)
gamekit_copy_example(integrated demo.html demo-page.js)
