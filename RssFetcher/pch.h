#pragma once

#pragma warning( disable: 4062 ) // C4062: enumerator 'enumerator' in switch of enum 'enum' is not handled
#pragma warning( disable: 4820 ) // C4820: 'bytes' bytes padding added after data member 'member'
#pragma warning( disable: 5045 ) // C5045: Compiler will insert Spectre mitigation for memory load if /Qspectre switch specified

#include <cerrno>
#include <ctime>

#include <chrono>
#include <format>
#include <iostream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

using std::max;
using std::min;

#define NOMINMAX
#pragma warning( push )
#pragma warning( disable: 4244 ) // C4244: 'conversion': conversion from 'type_1' to 'type_2', possible loss of data
#pragma warning( disable: 4365 ) // C4365: 'argument': conversion from 'type_1' to 'type_2', signed/unsigned mismatch
#pragma warning( disable: 4668 ) // C4668: 'symbol' is not defined as a preprocessor macro, replacing with '0' for 'directives'
#pragma warning( disable: 4865 ) // C4865: the underlying type of 'enum' will change when '/Zc:enumTypes' is specified on the command line
#pragma warning( disable: 5204 ) // C5204: 'member': class has virtual functions, but its trivial default constructor is not implicitly defined

#include <windows.h>

#include <comdef.h> 
#include <msxml6.h>
#include <shlwapi.h>
#include <winhttp.h>

#pragma warning( pop )

#include "sqlite3.h"

#include "Deleters.h"

//================================================
// Macros
//================================================

#if defined _DEBUG
#define DebugBreak( ) do { if ( IsDebuggerPresent( ) ) { __debugbreak( ); } } while ( 0 )
#else
#define DebugBreak( )
#endif

//================================================
// Type aliases
//================================================

template<typename T, GUID const* iid = &__uuidof( T )>
using ComPtr              = _com_ptr_t<_com_IIID<T, iid>>;

using IXMLDOMDocument2Ptr = ComPtr<IXMLDOMDocument2>;

//================================================
// External declarations
//================================================

extern std::unordered_map<std::wstring, std::chrono::weekday> const DayOfWeekMap;
