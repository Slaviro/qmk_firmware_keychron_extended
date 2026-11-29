OPT_DEFS += -DKEYCHRON_RGB_ENABLE -DRETAIL_DEMO_ENABLE
OPT_DEFS += -DRGB_MATRIX_REGIONS_ENABLE

RGB_MATRIX_CUSTOM_KB = yes
RGB_MATRIX_DIR = $(TOP_DIR)/keyboards/keychron/common/rgb

SRC += \
     $(RGB_MATRIX_DIR)/keychron_rgb.c \
     $(RGB_MATRIX_DIR)/per_key_rgb.c \
     $(RGB_MATRIX_DIR)/mixed_rgb.c \
     $(RGB_MATRIX_DIR)/retail_demo.c

VPATH += $(RGB_MATRIX_DIR)

# Ripple lighting effect, see ripple.h. Its settings are stored and exposed to VIA by kc_settings.c.
ifeq ($(strip $(RIPPLE_ENABLE)), yes)
OPT_DEFS += -DRIPPLE_ENABLE
SRC += $(RGB_MATRIX_DIR)/ripple.c
KC_SETTINGS_ENABLE = yes
endif

ifeq ($(strip $(HEATMAP_PLUS_ENABLE)), yes)
OPT_DEFS += -DHEATMAP_PLUS_ENABLE
SRC += $(RGB_MATRIX_DIR)/typing_heatmap_plus.c
KC_SETTINGS_ENABLE = yes
endif


