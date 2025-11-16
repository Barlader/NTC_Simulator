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
    component/MultiButton/multi_button.c
)
target_include_directories(app PRIVATE
    src
    component/MultiButton
)