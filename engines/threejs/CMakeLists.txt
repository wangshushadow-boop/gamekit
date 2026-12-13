# 引擎产品装配：通用模块绑定与各个游戏最终实现。
add_subdirectory(common)
if(GAMEKIT_BUILD_GAMES)
    add_subdirectory(nautilus)
endif()
if(GAMEKIT_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()
