idf_component_register(
    SRCS "main.c"
         "gamepad_hid.c"
         "iine_link.c"
         "iine_protocol.c"
         "hid_input.c"
         "gamepad_ui.c"
         "gamepad_view.c"
         "minesweeper.c"
         "minesweeper_store.c"
         "app_ui.c"
         "app_menu_view.c"
         "minesweeper_view.c"
         "jump_game.c"
         "jump_levels.c"
         "jump_store.c"
         "jump_view.c"
         "power_manager.c"
    INCLUDE_DIRS "."
    REQUIRES bsp bt esp_hw_support esp_timer nvs_flash
)

target_sources(${COMPONENT_LIB} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/../assets/fonts/gamepad_cjk_16.c"
    "${CMAKE_CURRENT_LIST_DIR}/../assets/fonts/gamepad_cjk_20.c"
    "${CMAKE_CURRENT_LIST_DIR}/../assets/fonts/gamepad_cjk_24.c"
)
