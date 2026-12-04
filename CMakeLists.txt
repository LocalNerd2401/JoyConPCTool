cmake_minimum_required(VERSION 3.24)
project(JoyConHub VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)

set(CMAKE_POSITION_INDEPENDENT_CODE ON) # lets the static libraries go into libjoycon.so on Linux

option(JOYCONHUB_BUILD_APP "Build the Joy Con HUB desktop app (otherwise only the core library)" ON)
option(JOYCONHUB_BUILD_C_LIBRARY "Build joycon.dll / libjoycon.so for plain C programs" OFF)

# Filled in by the release button on GitHub (.github/workflows/build.yml). No address = no update check.
set(JOYCONHUB_VERSION "${PROJECT_VERSION}" CACHE STRING "Version shown to users")
set(JOYCONHUB_UPDATE_URL "" CACHE STRING "GitHub releases page to check for updates")

include(FetchContent)

# --- hidapi: Joy-Con 1 / Pro Controller over Bluetooth HID ---------------------------------
set(HIDAPI_WITH_LIBUSB OFF CACHE BOOL "" FORCE)
set(HIDAPI_BUILD_HIDTEST OFF CACHE BOOL "" FORCE)
FetchContent_Declare(hidapi
	GIT_REPOSITORY https://github.com/libusb/hidapi.git
	GIT_TAG        hidapi-0.16.0
	GIT_SHALLOW    TRUE)

# --- GamepadMotionHelpers (MIT, header-only): gyro calibration + sensor fusion ---------------
FetchContent_Declare(gamepadmotion
	GIT_REPOSITORY https://github.com/JibbSmart/GamepadMotionHelpers.git
	GIT_TAG        f1a76007ec058122a4bb6f19c816c6c0c7b7f12a
	SYSTEM)

FetchContent_MakeAvailable(hidapi gamepadmotion)

add_subdirectory(core)

if(JOYCONHUB_BUILD_C_LIBRARY)
	add_subdirectory(capi)
endif()

if(JOYCONHUB_BUILD_APP)
	# --- SDL3: window + renderer only (its own joystick/HID code is switched off so it never
	# competes with JoyConCore for the controllers) ------------------------------------------
	set(SDL_SHARED OFF CACHE BOOL "" FORCE)
	set(SDL_STATIC ON CACHE BOOL "" FORCE)
	set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
	set(SDL_JOYSTICK OFF CACHE BOOL "" FORCE)
	set(SDL_HAPTIC OFF CACHE BOOL "" FORCE)
	set(SDL_HIDAPI OFF CACHE BOOL "" FORCE)
	set(SDL_SENSOR OFF CACHE BOOL "" FORCE)
	set(SDL_CAMERA OFF CACHE BOOL "" FORCE)
	set(SDL_AUDIO OFF CACHE BOOL "" FORCE)
	FetchContent_Declare(SDL3
		GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
		GIT_TAG        release-3.4.8
		GIT_SHALLOW    TRUE)

	# --- Dear ImGui ---------------------------------------------------------------------
	FetchContent_Declare(imgui
		GIT_REPOSITORY https://github.com/ocornut/imgui.git
		GIT_TAG        v1.93.1
		GIT_SHALLOW    TRUE)

	FetchContent_MakeAvailable(SDL3 imgui)

	add_library(imgui STATIC
		${imgui_SOURCE_DIR}/imgui.cpp
		${imgui_SOURCE_DIR}/imgui_draw.cpp
		${imgui_SOURCE_DIR}/imgui_tables.cpp
		${imgui_SOURCE_DIR}/imgui_widgets.cpp
		${imgui_SOURCE_DIR}/imgui_demo.cpp
		${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp
		${imgui_SOURCE_DIR}/backends/imgui_impl_sdlrenderer3.cpp)
	target_include_directories(imgui PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
	target_link_libraries(imgui PUBLIC SDL3::SDL3)

	add_subdirectory(app)
endif()
