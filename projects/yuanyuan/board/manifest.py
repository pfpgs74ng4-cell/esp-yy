include("$(PORT_DIR)/boards/manifest.py")
freeze("$(BOARD_DIR)/frozen", ("boot.py", "main.py", "_wifi_config.py", "_file_server.py", "_app_manager.py"))
freeze("$(WEB_BUILD_DIR)", "_web_pages.py")
freeze("$(BOARD_DIR)/frozen", "display.py")

