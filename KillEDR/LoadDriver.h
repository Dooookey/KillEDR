#pragma once
#include <Windows.h>
#include <ShlObj.h>  // SHGetFolderPathA
#include <iostream>

#pragma comment(lib, "Shell32.lib")

BOOLEAN WINAPI R3_LoadDriverApi(std::string szDriverName, unsigned char* sysdata, size_t size);
bool InstallDriver(std::string path, std::string serviceName, unsigned char* sysdata, size_t size);
bool LoadDriver(const std::string& drvName, const std::string& drvPath);
bool UnloadDriver(const std::string& drvName);
bool EnsureDriverRunning(const std::string& drvName);