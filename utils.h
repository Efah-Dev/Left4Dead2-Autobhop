#ifndef UTILS_H
#define UTILS_H

#include <Windows.h>

#include <cstdint>

/// <summary>
/// Finds the first running process whose executable name matches (case-insensitive).
/// </summary>
/// <param name="exeName">Executable file name, e.g. L"left4dead2.exe".</param>
/// <returns>The process id, or 0 if no such process is running.</returns>
DWORD find_process_id_by_name(const wchar_t* exeName) noexcept;

/// <summary>
/// Gets the base address of a module loaded in another process.
/// </summary>
/// <param name="processId">The target process id.</param>
/// <param name="moduleName">Module file name (case-insensitive), e.g. L"client.dll".</param>
/// <returns>
/// The base address, or 0 if the module is not loaded yet or the module list
/// could not be read (this happens while a process is still starting up).
/// </returns>
std::uintptr_t get_module_base_address(DWORD processId, const wchar_t* moduleName) noexcept;

#endif
