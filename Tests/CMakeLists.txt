# 모든 플랫폼에서 테스트를 돌리기 위한 빌드. Visual Studio 프로젝트는 premake가 만든다.
#   cmake -S Tests -B Build/CMake
#   cmake --build Build/CMake --config Debug
#   ctest --test-dir Build/CMake -C Debug --output-on-failure
cmake_minimum_required(VERSION 3.20)
project(DreamSTLTests CXX)

file(GLOB SOURCES CONFIGURE_DEPENDS Source/*.cpp)
add_executable(DreamSTLTests ${SOURCES})

target_compile_features(DreamSTLTests PRIVATE cxx_std_20)
target_include_directories(DreamSTLTests PRIVATE ../Include)

if(MSVC)
	target_compile_options(DreamSTLTests PRIVATE /W4 /WX /utf-8 /permissive- /Zc:__cplusplus /MP)
else()
	target_compile_options(DreamSTLTests PRIVATE -Wall -Wextra -Werror
		-Wno-range-loop-construct) # 복사하며 순회하는 것도 테스트한다
	option(SANITIZE "Address, UndefinedBehavior 검사" ON)
	if(SANITIZE)
		target_compile_options(DreamSTLTests PRIVATE -fsanitize=address,undefined -fno-sanitize-recover=all)
		target_link_options(DreamSTLTests PRIVATE -fsanitize=address,undefined)
	endif()
endif()

enable_testing()
add_test(NAME DreamSTLTests COMMAND DreamSTLTests)
