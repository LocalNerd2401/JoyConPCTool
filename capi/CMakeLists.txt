# The controller library for plain C programs: joycon.dll / libjoycon.so
add_library(joycon SHARED joycon.cpp)
target_compile_definitions(joycon PRIVATE JOYCON_BUILDING)
target_include_directories(joycon PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(joycon PRIVATE JoyConCore)

add_executable(joycon_example example.c)
target_link_libraries(joycon_example PRIVATE joycon)

install(TARGETS joycon
	RUNTIME DESTINATION . COMPONENT capi
	LIBRARY DESTINATION . COMPONENT capi
	ARCHIVE DESTINATION . COMPONENT capi)
install(FILES joycon.h example.c README.txt DESTINATION . COMPONENT capi)
install(FILES ${gamepadmotion_SOURCE_DIR}/LICENSE DESTINATION licenses RENAME GamepadMotionHelpers.txt COMPONENT capi)
install(FILES ${hidapi_SOURCE_DIR}/LICENSE-bsd.txt DESTINATION licenses RENAME hidapi.txt COMPONENT capi)
if(UNIX)
	install(FILES ${PROJECT_SOURCE_DIR}/linux/60-joyconhub.rules DESTINATION . COMPONENT capi)
endif()
