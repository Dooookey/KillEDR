#include "LoadDriver.h"

unsigned char EncodeTable[10] =
{
	0x12, 0x34, 0x78, 0x45, 0xcd, 0xcc, 0xd0, 0xe0, 0xac, 0x99
};

BOOLEAN WINAPI R3_LoadDriverApi(std::string szDriverName, unsigned char* sysdata, size_t size)
{
	std::cout << "[+] Start Load Driver: " << szDriverName << std::endl;

	char szDesktopPath[MAX_PATH] = { 0 };

	// CSIDL_DESKTOP 获取当前用户桌面目录
	if (FAILED(SHGetFolderPathA(nullptr, CSIDL_DESKTOP, nullptr, 0, szDesktopPath))) {
		std::cerr << "Failed to get desktop path!" << std::endl;
		return 1;
	}

	std::string DriverPath = szDesktopPath;

	// 如果路径末尾没有 '\'，补上
	if (DriverPath.back() != '\\' && DriverPath.back() != '/')
		DriverPath += '\\';

	// 拼接驱动名
	DriverPath += szDriverName;

	// 如果驱动名没有 .sys 后缀，则补上
	if (DriverPath.find(".sys") == std::string::npos)
		DriverPath += ".sys";

	std::cout << "[*] Full driver path: " << DriverPath << std::endl;

	return InstallDriver(DriverPath, szDriverName, sysdata, size);
}
// 安装驱动
bool InstallDriver(std::string path, std::string serviceName, unsigned char* sysdata, size_t size)
{
	DWORD dwImageSize;
	HANDLE hFile;
	DWORD dwByteWrite;
	CHAR str[512] = { 0 };

	UnloadDriver(serviceName);

	// 查询驱动状态，如果是STOP，重新启动驱动，确保只有第一次加载驱动
	if (EnsureDriverRunning(serviceName))
	{
		return true;
	}

	// 在自定义资源中释放出sys
	dwImageSize = (DWORD)size;
	unsigned char* pMemory = (unsigned char*)malloc(dwImageSize);
	if (!pMemory)return false;
	memcpy(pMemory, sysdata, dwImageSize);
	for (ULONG i = 0; i < dwImageSize; i++)
	{
		int index = i % sizeof(EncodeTable);
		pMemory[i] ^= EncodeTable[index];
	}
	hFile = CreateFileA(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	if (hFile == INVALID_HANDLE_VALUE)
	{
		std::cout << "[*] CreateFileA Failed: " << path.c_str() << std::endl;
		return false;
	}
	if (!WriteFile(hFile, pMemory, dwImageSize, &dwByteWrite, NULL))
	{
		std::cout << "WriteFile Failed: " << path.c_str() << std::endl;
		CloseHandle(hFile);
		return false;
	}
	if (dwByteWrite != dwImageSize)
	{
		std::cout << "dwByteWrite != dwImageSize Failed: " << path.c_str() << std::endl;
		CloseHandle(hFile);
		return false;
	}
	CloseHandle(hFile);
	// 安装驱动
	if (!LoadDriver(serviceName, path))
	{
		std::cout << "load Failed: " << path.c_str() << std::endl;
		DeleteFileA(path.c_str());
		return false;
	}
	DeleteFileA(path.c_str());
	return true;
}
// 加载驱动
bool LoadDriver(const std::string& drvName, const std::string& drvPath) {
	SC_HANDLE hSCM = OpenSCManagerA(nullptr, nullptr, SC_MANAGER_ALL_ACCESS);
	if (!hSCM) {
		std::cerr << "OpenSCManager failed: " << GetLastError() << std::endl;
		return false;
	}

	SC_HANDLE hService = OpenServiceA(hSCM, drvName.c_str(), SERVICE_ALL_ACCESS);
	if (!hService) {
		if (GetLastError() == ERROR_SERVICE_DOES_NOT_EXIST) {
			// 服务不存在，尝试创建
			hService = CreateServiceA(
				hSCM,
				drvName.c_str(),         // 服务名
				drvName.c_str(),         // 显示名
				SERVICE_ALL_ACCESS,
				SERVICE_KERNEL_DRIVER,
				SERVICE_DEMAND_START,
				SERVICE_ERROR_NORMAL,
				drvPath.c_str(),         // 驱动路径
				nullptr, nullptr, nullptr, nullptr, nullptr
			);
			if (!hService) {
				std::cerr << "CreateService failed: " << GetLastError() << std::endl;
				CloseServiceHandle(hSCM);
				return false;
			}
			std::cout << "[+] Service created successfully." << "=>" << drvName << std::endl;
		}
		else {
			std::cerr << "[*] OpenService failed: " << GetLastError() << std::endl;
			CloseServiceHandle(hSCM);
			return false;
		}
	}
	else {
		std::cout << "[*] Service already exists." << std::endl;
	}

	// 启动服务
	if (!StartServiceA(hService, 0, nullptr)) {
		DWORD err = GetLastError();
		if (err == ERROR_SERVICE_ALREADY_RUNNING) {
			std::cout << "[*] Driver already running." << std::endl;
		}
		else if (err == ERROR_INVALID_SERVICE_CONTROL) {
			std::cerr << "StartService failed: ERROR_INVALID_SERVICE_CONTROL (可能驱动不支持卸载)" << std::endl;
			CloseServiceHandle(hService);
			CloseServiceHandle(hSCM);
			return false;
		}
		else {
			std::cerr << "StartService failed: " << err << std::endl;
			CloseServiceHandle(hService);
			CloseServiceHandle(hSCM);
			return false;
		}
	}
	else {
		std::cout << "[+] Driver started successfully." << "=>" << drvName << std::endl;
	}

	CloseServiceHandle(hService);
	CloseServiceHandle(hSCM);
	return true;
}
// 卸载驱动
bool UnloadDriver(const std::string& drvName) {
	// 打开服务管理器
	SC_HANDLE hSCM = OpenSCManagerA(nullptr, nullptr, SC_MANAGER_ALL_ACCESS);
	if (!hSCM) {
		std::cerr << "OpenSCManager failed: " << GetLastError() << std::endl;
		return false;
	}

	// 打开服务
	SC_HANDLE hService = OpenServiceA(hSCM, drvName.c_str(), SERVICE_STOP | DELETE | SERVICE_QUERY_STATUS);
	if (!hService) {
		std::cerr << "[*] OpenService failed: " << GetLastError() << std::endl;
		CloseServiceHandle(hSCM);
		return false;
	}

	// 查询服务状态
	SERVICE_STATUS status{};
	if (!QueryServiceStatus(hService, &status)) {
		std::cerr << "QueryServiceStatus failed: " << GetLastError() << std::endl;
		CloseServiceHandle(hService);
		CloseServiceHandle(hSCM);
		return false;
	}

	// 停止服务（如果正在运行）
	if (status.dwCurrentState != SERVICE_STOPPED) {
		if (!ControlService(hService, SERVICE_CONTROL_STOP, &status)) {
			DWORD err = GetLastError();
			if (err == ERROR_SERVICE_NOT_ACTIVE) {
				std::cout << "[*] Driver already stopped." << std::endl;
			}
			else {
				std::cerr << "[*] ControlService failed: " << err << std::endl;
				CloseServiceHandle(hService);
				CloseServiceHandle(hSCM);
				return false;
			}
		}
		else {
			std::cout << "[+] Driver stopped successfully." << std::endl;
		}
	}

	// 删除服务
	if (!DeleteService(hService)) {
		DWORD err = GetLastError();
		std::cerr << "DeleteService failed: " << err << std::endl;
	}
	else {
		std::cout << "[+] Service deleted successfully." << std::endl;
	}

	CloseServiceHandle(hService);
	CloseServiceHandle(hSCM);
	return true;
}

// 查询驱动状态，STOP状态重新启动
bool EnsureDriverRunning(const std::string& drvName) {
	SC_HANDLE hSCM = OpenSCManagerA(nullptr, nullptr, SC_MANAGER_ALL_ACCESS);
	if (!hSCM) {
		std::cerr << "OpenSCManager failed: " << GetLastError() << std::endl;
		return false;
	}

	SC_HANDLE hService = OpenServiceA(hSCM, drvName.c_str(), SERVICE_ALL_ACCESS);
	if (!hService) {
		std::cerr << "[*] OpenService failed: " << GetLastError() << std::endl;
		CloseServiceHandle(hSCM);
		return false;
	}

	SERVICE_STATUS status{};
	if (!QueryServiceStatus(hService, &status)) {
		std::cerr << "QueryServiceStatus failed: " << GetLastError() << std::endl;
		CloseServiceHandle(hService);
		CloseServiceHandle(hSCM);
		return false;
	}

	if (status.dwCurrentState == SERVICE_STOPPED) {
		std::cout << "[*] Driver is stopped, starting now..." << std::endl;
		if (!StartServiceA(hService, 0, nullptr)) {
			DWORD err = GetLastError();
			if (err == ERROR_SERVICE_ALREADY_RUNNING) {
				std::cout << "[*] Driver already running" << std::endl;
			}
			else {
				std::cerr << "StartService failed: " << err << std::endl;
				CloseServiceHandle(hService);
				CloseServiceHandle(hSCM);
				return false;
			}
		}
		else {
			std::cout << "[+] Driver started successfully." << std::endl;
		}
	}
	else {
		std::cout << "[*] Driver current state: " << status.dwCurrentState << std::endl;
	}

	CloseServiceHandle(hService);
	CloseServiceHandle(hSCM);
	return true;
}