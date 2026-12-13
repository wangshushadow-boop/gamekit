if(NOT TARGET RecastNavigation::Recast OR NOT TARGET RecastNavigation::Detour)
    find_package(recastnavigation 1.6 CONFIG QUIET)
endif()
if(NOT TARGET RecastNavigation::Recast OR NOT TARGET RecastNavigation::Detour)
    message(FATAL_ERROR
        "缺少 RecastNavigation 1.6 SDK。请用 -DCMAKE_PREFIX_PATH=<安装目录> 指定本地 SDK，"
        "或设置 -DGAMEKIT_NAVIGATION_BACKEND=interface 仅使用接口。")
endif()

add_library(gamekit_navigation_recast STATIC
    builder.cpp
    world.cpp
    query.cpp
    path.cpp
)
set_target_properties(gamekit_navigation_recast PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_link_libraries(gamekit_navigation_recast
    PUBLIC gamekit::navigation
    PRIVATE RecastNavigation::Recast RecastNavigation::Detour)

if(BUILD_TESTING)
    add_executable(navigation_recast_memory_test ../../tests/recast_memory_test.cpp)
    target_link_libraries(navigation_recast_memory_test PRIVATE gamekit_navigation_recast RecastNavigation::Recast)
    add_test(NAME navigation.recast_memory COMMAND navigation_recast_memory_test)
endif()
