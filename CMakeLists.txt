cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(my_app)
target_sources(app PRIVATE
    src/main.c
    src/input.c
    src/key.c
    src/encoder.c
    src/tmr_cnt.c
    src/mcp4728.c
    src/mcp4728_zbus.c
    src/mcp4728_task.c
    src/statemachine_zbus.c
    src/statemachine_task.c
    src/gd25qxx.c
    src/mcp4728_test.c
    src/st7735s.c
    src/parameter.c
    src/uart_protocol.c
    src/ntc_storage.c
    src/ntc_table_manager.c
    component/MultiButton/multi_button.c
)
target_include_directories(app PRIVATE
    src
    component/MultiButton
)