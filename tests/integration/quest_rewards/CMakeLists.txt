add_executable(quest_rewards_demo main.cpp)
target_link_libraries(quest_rewards_demo PRIVATE
    gamekit::quest gamekit::objective gamekit::reservation gamekit::loot)
add_test(NAME integration.quest_rewards COMMAND quest_rewards_demo)
