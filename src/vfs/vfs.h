#pragma once
#include <string>
#include <vector>
#include <cstdint>

void VFS_EnableCustomSkins(bool on);     // index game/data/mods/custom_skins above the game files (call before VFS_Init)
void VFS_Init();
void VFS_Shutdown();   // forgets the index (a later VFS_Init builds it again); for the end of the program and for tests
bool VFS_Resolve(const std::string& virtual_path, std::string& out_real_path);
// Resolve through the index of the game folders only (no probing of the disk); what VFS_Resolve does after its file system checks.
bool VFS_ResolveIndexed(const std::string& virtual_path, std::string& out_real_path);
bool VFS_FindFile(const std::string& filename, std::string& out_real_path);
bool VFS_ReadFile(const std::string& virtual_path, std::vector<uint8_t>& out_bytes);
bool VFS_ReadString(const std::string& virtual_path, std::string& out_str);
bool VFS_FileExists(const std::string& virtual_path);
bool VFS_DirectoryExists(const std::string& virtual_dir);
void VFS_SetMemoryFile(const std::string& virtual_path, const std::string& content);
bool VFS_GetMemoryFile(const std::string& virtual_path, std::string& out_content);
std::vector<std::string> VFS_ListFiles(const std::string& dir, const std::string& ext = "");
