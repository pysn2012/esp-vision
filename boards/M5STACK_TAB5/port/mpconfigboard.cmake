set(IDF_TARGET esp32p4)

set(SDKCONFIG_DEFAULTS
    boards/sdkconfig.base
    boards/M5STACK_TAB5/sdkconfig.m5stack_tab5
    boards/M5STACK_TAB5/sdkconfig.defaults.board
    boards/M5STACK_TAB5/sdkconfig.board
)

set(MICROPY_PY_BTREE OFF)
