#pragma once

#include "mt/mt.h"

#include <string>
#include <optional>

std::optional<std::wstring> get_dti_dump_output_file();
void setup_dti_size_hook();
void dump_all_dti(MtObject* skeleton_main, std::wstring output_file);