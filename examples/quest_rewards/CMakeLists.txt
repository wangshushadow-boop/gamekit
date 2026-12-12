add_executable(quest_rewards_demo main.cpp)
target_link_libraries(quest_rewards_demo PRIVATE
    gamekit::quest gamekit::objective gamekit::reservation gamekit::loot)
if(BUILD_TESTING)
    add_test(NAME examples.quest_rewards COMMAND quest_rewards_demo)
endif()
