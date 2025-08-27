#pragma once

#include <cstdint>

template <typename Ret, typename... Params>
inline Ret call(uintptr_t address, Params... args) { 
	using FuncPtr = Ret(*)(Params...);
	auto func = reinterpret_cast<FuncPtr>(address);
	return func(args...);
}