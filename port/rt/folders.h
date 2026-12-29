#pragma once
#include "vfs.h"

namespace vp {

bool folder_path(const char* path, char out[kVfsName]);
bool folder_exists(const char* path);
bool folder_add(const char* path);
bool folder_remove(const char* path);
bool folder_next(const char* folder, int* next, char out[kVfsName], const VfsFile** file);
struct FolderItem { char name[kVfsName]; uint64_t size, time; bool folder; };
bool folder_item(const char* folder, int* next, FolderItem* out);
bool name_matches(const char* pattern, const char* name);

}
