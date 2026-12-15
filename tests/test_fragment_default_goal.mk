ifeq ($(strip $(FRAGMENT)),)
$(error FRAGMENT is required)
endif

include $(FRAGMENT)

.PHONY: consumer-default

consumer-default:
	test "$(.DEFAULT_GOAL)" = "consumer-default"
ifdef EXPECT_ASSETS_DIR
	test "$(KILIX_ASSETS_BUILD_DIR)" = "$(EXPECT_ASSETS_DIR)"
	test "$(KILIX_ASSETS_LIB)" = "$(EXPECT_ASSETS_DIR)/libkilix-assets.a"
endif
