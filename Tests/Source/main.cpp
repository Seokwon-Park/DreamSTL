// Tests/Source/main.cpp
// 사용법
//   DreamSTL.Tests.exe            모든 테스트 실행
//   DreamSTL.Tests.exe Array.     이름에 "Array."가 들어간 테스트만 실행
#include "TestFramework.h"

int main(int _argc, char** _argv)
{
	const char* filter = (_argc > 1) ? _argv[1] : nullptr;
	return DreamSTL::Test::RunAllTests(filter);
}
