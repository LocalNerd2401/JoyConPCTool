# JoyConCore: the controller library. Depends only on hidapi and the system's Bluetooth (+ header-only GamepadMotionHelpers),
# so it can later be dropped into the UE plugin's ThirdParty folder unchanged.
add_library(JoyConCore STATIC
	src/Types.cpp
	src/Log.cpp
	src/Rumble.cpp
	src/Manager.cpp
	src/Pointer.cpp
	src/JoyCon1Device.cpp
	src/JoyCon2Device.cpp
	src/JoyCon2Protocol.cpp)

# Joy-Con 2 Bluetooth: the Windows API (C++/WinRT, part of the Windows SDK), or a socket plus D-Bus on Linux.
if(WIN32)
	target_sources(JoyConCore PRIVATE src/JoyCon2ScannerWindows.cpp src/JoyCon2LinkWindows.cpp)
	target_link_libraries(JoyConCore PUBLIC windowsapp)
else()
	find_package(PkgConfig REQUIRED)
	pkg_check_modules(LIBSYSTEMD REQUIRED IMPORTED_TARGET libsystemd)
	target_sources(JoyConCore PRIVATE src/JoyCon2ScannerLinux.cpp src/JoyCon2LinkLinux.cpp)
	target_link_libraries(JoyConCore PRIVATE PkgConfig::LIBSYSTEMD)
endif()

target_include_directories(JoyConCore
	PUBLIC  ${CMAKE_CURRENT_SOURCE_DIR}/include
	PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)

target_link_libraries(JoyConCore
	PUBLIC  hidapi::hidapi
	PRIVATE GamepadMotionHelpers::GamepadMotionHelpers)

if(MSVC)
	target_compile_options(JoyConCore PRIVATE /W4 /permissive-)
else()
	target_compile_options(JoyConCore PRIVATE -Wall -Wextra)
	find_package(Threads REQUIRED)
	target_link_libraries(JoyConCore PUBLIC Threads::Threads)
endif()
