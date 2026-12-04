add_executable(JoyConHub
	main.cpp
	HubUI.cpp
	ControllerArt.cpp
	Updater.cpp)
set_source_files_properties(Updater.cpp PROPERTIES COMPILE_DEFINITIONS
	"_CRT_SECURE_NO_WARNINGS;JOYCONHUB_VERSION=\"${JOYCONHUB_VERSION}\";JOYCONHUB_UPDATE_URL=\"${JOYCONHUB_UPDATE_URL}\"")

# No console window in the version people download
set_target_properties(JoyConHub PROPERTIES WIN32_EXECUTABLE $<NOT:$<CONFIG:Debug>>)

# App icon (Explorer, taskbar and window). Drawn by assets/make_icon.ps1.
if(WIN32)
	target_sources(JoyConHub PRIVATE assets/JoyConHub.rc)
	set_source_files_properties(assets/JoyConHub.rc PROPERTIES OBJECT_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/assets/JoyConHub.ico)
endif()

target_link_libraries(JoyConHub PRIVATE JoyConCore imgui SDL3::SDL3)

if(MSVC)
	target_compile_options(JoyConHub PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/W4 /permissive->)
	set_property(DIRECTORY ${CMAKE_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT JoyConHub)
else()
	target_compile_options(JoyConHub PRIVATE -Wall -Wextra)
endif()

install(TARGETS JoyConHub RUNTIME DESTINATION . COMPONENT app)
if(UNIX)
	install(FILES ${PROJECT_SOURCE_DIR}/linux/60-joyconhub.rules ${PROJECT_SOURCE_DIR}/linux/README.txt DESTINATION . COMPONENT app)
endif()
