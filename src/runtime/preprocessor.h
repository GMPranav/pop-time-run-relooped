#pragma once
#include <string>
#include <unordered_set>

void Preprocessor_Init();
void Preprocessor_Define(const std::string& symbol);
void Preprocessor_Undefine(const std::string& symbol);
bool Preprocessor_IsDefined(const std::string& symbol);

std::string Preprocessor_Process(const std::string& script_source);
