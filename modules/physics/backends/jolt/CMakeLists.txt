if(NOT TARGET Jolt::Jolt)
    find_package(Jolt CONFIG QUIET)
endif()
if(NOT TARGET Jolt::Jolt AND DEFINED GAMEKIT_ROOT AND EXISTS "${GAMEKIT_ROOT}/build/deps/jolt-5.3/Build/CMakeLists.txt")
    # 直接编译现有源码缓存，Windows 客户端和 WSL 服务端使用各自的工具链。
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
    set(OVERRIDE_CXX_FLAGS OFF)
    set(USE_STATIC_MSVC_RUNTIME_LIBRARY OFF)
    set(INTERPROCEDURAL_OPTIMIZATION OFF)
    set(ENABLE_INSTALL OFF)
    add_subdirectory("${GAMEKIT_ROOT}/build/deps/jolt-5.3/Build" jolt EXCLUDE_FROM_ALL)
endif()
if(NOT TARGET Jolt::Jolt)
    message(FATAL_ERROR "缺少 Jolt 5.3。请通过 CMAKE_PREFIX_PATH 指定本地 SDK，或设置 GAMEKIT_PHYSICS_BACKEND=interface 仅使用接口。")
endif()
add_library(gamekit_physics_jolt STATIC
    runtime.cpp
    world.cpp
    body.cpp
    character.cpp
    snapshot.cpp
)
set_target_properties(gamekit_physics_jolt PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_link_libraries(gamekit_physics_jolt PUBLIC gamekit::physics PRIVATE Jolt::Jolt)
