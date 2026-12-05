add_executable(JoyConHub
	main.cpp
	HubUI.cpp
	ControllerArt.cpp
	Updater.cpp
	Reporter.cpp
	CrashCatcher.cpp)
set_source_files_properties(Updater.cpp Reporter.cpp PROPERTIES COMPILE_DEFINITIONS
	"_CRT_SECURE_NO_WARNINGS;JOYCONHUB_VERSION=\"${JOYCONHUB_VERSION}\";JOYCONHUB_UPDATE_URL=\"${JOYCONHUB_UPDATE_URL}\"")

# Licenses of the libraries inside the app, shown by its Licenses button. New library = new line here.
set(LICENSE_LIST "")
function(add_license Name File)
	file(READ "${File}" Text)
	string(REPLACE "\r" "" Text "${Text}")
	if(ARGC GREATER 2) # same license, different authors
		string(REGEX REPLACE "Copyright[^\n]*" "${ARGV2}" Text "${Text}")
	endif()
	set(LICENSE_LIST "${LICENSE_LIST}\t{ \"${Name}\", R\"LICENSE(${Text})LICENSE\" },\n" PARENT_SCOPE)
endfunction()
add_license("SDL" "${SDL3_SOURCE_DIR}/LICENSE.txt")
add_license("yuv2rgb (part of SDL)" "${SDL3_SOURCE_DIR}/src/video/yuv2rgb/LICENSE")
add_license("Dear ImGui" "${imgui_SOURCE_DIR}/LICENSE.txt")
add_license("Proggy fonts (part of Dear ImGui)" "${imgui_SOURCE_DIR}/LICENSE.txt"
	"Copyright (c) 2004, 2005, 2019, 2023 Tristan Grimmer\nCopyright (c) 2026 Disco Hello")
add_license("stb (part of Dear ImGui)" "${imgui_SOURCE_DIR}/LICENSE.txt" "Copyright (c) 2017 Sean Barrett")
add_license("hidapi" "${hidapi_SOURCE_DIR}/LICENSE-bsd.txt")
add_license("GamepadMotionHelpers" "${gamepadmotion_SOURCE_DIR}/LICENSE")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/Licenses.inl" CONTENT "@LICENSE_LIST@" @ONLY)
target_include_directories(JoyConHub PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")

# No console window in the version people download
set_target_properties(JoyConHub PROPERTIES WIN32_EXECUTABLE $<NOT:$<CONFIG:Debug>>)

if(UNIX)
	target_sources(JoyConHub PRIVATE BluetoothFix.cpp)
endif()

# For crash reports. Windows: function names go into JoyConHub.pdb. Linux: they stay in the app.
if(MSVC)
	target_link_options(JoyConHub PRIVATE $<$<CONFIG:Release>:/DEBUG /OPT:REF /OPT:ICF>)
else()
	set_target_properties(JoyConHub PROPERTIES ENABLE_EXPORTS ON)
endif()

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
