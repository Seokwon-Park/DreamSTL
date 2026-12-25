workspace "DreamTL"
	architecture "x64"
	configurations { "Debug", "Release" }
	startproject "DreamTL.Tests"

include "premake5.lua"
include "Tests"