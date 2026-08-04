#include "pch.h"

#undef DEBUG_MODE

#include "Deleters.h"
#include "Weather.h"
#include "Database.h"

//================================================
// Global constants
//================================================

std::unordered_map<std::wstring, std::chrono::weekday> const DayOfWeekMap {
    { L"Sunday",    std::chrono::Sunday    },
    { L"Monday",    std::chrono::Monday    },
    { L"Tuesday",   std::chrono::Tuesday   },
    { L"Wednesday", std::chrono::Wednesday },
    { L"Thursday",  std::chrono::Thursday  },
    { L"Friday",    std::chrono::Friday    },
    { L"Saturday",  std::chrono::Saturday  }
};

namespace {

    //================================================
    // Data types
    //================================================

    struct HttpResponse {
        std::wstring      lastModified;
        std::vector<BYTE> body;
        DWORD             statusCode   { };
    };

    //================================================
    // Constants
    //================================================

    wchar_t const* DatabaseFileName { L"F:\\IceKarma\\Weather\\weather_data.sqlite"              };
    wchar_t const* FeedUrl          { L"https://weather.gc.ca/rss/weather/49.174_-122.828_e.xml" };
    wchar_t const* RegistryKeyName  { L"SOFTWARE\\Zive Technology Research\\RssFetcher"          };

    //================================================
    // Globals
    //================================================

    WeatherFeed* pWeatherFeed;

    //================================================
    // Functions
    //================================================

    std::wstring Utf8StringToWString( std::string const& utf8Str ) {
        if ( utf8Str.empty( ) ) {
            DebugBreak( );
            return { };
        }

        DWORD lastError;

        SetLastError( ERROR_SUCCESS );
        int sizeNeeded { MultiByteToWideChar( CP_UTF8, 0, utf8Str.data( ), static_cast<int>( utf8Str.size( ) ), nullptr, 0 ) };
        lastError = GetLastError( );
        if ( sizeNeeded <= 0 ) {
            DebugBreak( );
            throw std::runtime_error { std::format( "MultiByteToWideChar failed to calculate string size: error {}", lastError ) };
        }

        std::wstring result( static_cast<size_t>( sizeNeeded ), '\0' );

        SetLastError( ERROR_SUCCESS );
        int convertedLength { MultiByteToWideChar( CP_UTF8, 0, utf8Str.data( ), static_cast<int>( utf8Str.size( ) ), result.data( ), sizeNeeded ) };
        lastError = GetLastError( );
        if ( convertedLength <= 0 ) {
            DebugBreak( );
            throw std::runtime_error { std::format( "MultiByteToWideChar failed to convert string: error {}", lastError ) };
        }

        return result;
    }

    std::string WStringToUtf8String( std::wstring const& wstr ) {
        if ( wstr.empty( ) ) {
            DebugBreak( );
            return { };
        }

        DWORD lastError;

        SetLastError( ERROR_SUCCESS );
        int sizeNeeded { WideCharToMultiByte( CP_UTF8, 0, wstr.data( ), static_cast<int>( wstr.size( ) ), nullptr, 0, nullptr, nullptr ) };
        lastError = GetLastError( );
        if ( sizeNeeded <= 0 ) {
            DebugBreak( );
            throw std::runtime_error { std::format( "WideCharToMultiByte failed to calculate string size: error {}", lastError ) };
        }

        std::string result( static_cast<size_t>( sizeNeeded ), 0 );

        SetLastError( ERROR_SUCCESS );
        int convertedLength { WideCharToMultiByte( CP_UTF8, 0, wstr.data( ), static_cast<int>( wstr.size( ) ), result.data( ), sizeNeeded, nullptr, nullptr ) };
        lastError = GetLastError( );
        if ( convertedLength <= 0 ) {
            DebugBreak( );
            throw std::runtime_error { std::format( "WideCharToMultiByte failed to convert string: error {}", lastError ) };
        }

        return result;
    }

    [[maybe_unused]]
    SYSTEMTIME HttpDateToSystemTime( std::wstring const& httpDate ) {
        if ( httpDate.empty( ) ) {
            DebugBreak( );
            return { };
        }

        SYSTEMTIME sysTime;
        BOOL       success;
        DWORD      lastError;

        SetLastError( ERROR_SUCCESS );
        success   = WinHttpTimeToSystemTime( httpDate.c_str( ), &sysTime );
        lastError = GetLastError( );
        if ( !success ) {
            DebugBreak( );
            throw std::runtime_error { std::format( "Failed to parse HTTP date string: error {}", lastError ) };
        }

        return sysTime;
    }

    constexpr tm SystemTimeToTm( SYSTEMTIME const& sysTime ) {
        return {
            sysTime.wSecond,
            sysTime.wMinute,
            sysTime.wHour,
            sysTime.wDay,
            sysTime.wMonth - 1,
            sysTime.wYear  - 1900,
        };
    }

    [[maybe_unused]]
    std::wstring GetLastModified( ) {
        LSTATUS status;
        DWORD   dataSize { };

        status = RegGetValueW( HKEY_CURRENT_USER, RegistryKeyName, L"LastModified", RRF_RT_REG_SZ, nullptr, nullptr, &dataSize );
        if ( ( status != ERROR_SUCCESS ) || ( dataSize == 0 ) ) {
            DebugBreak( );
            return L"";
        }

        std::wstring result( dataSize / sizeof( wchar_t ), L'\0' );
        status = RegGetValueW( HKEY_CURRENT_USER, RegistryKeyName, L"LastModified", RRF_RT_REG_SZ, nullptr, &result[0], &dataSize );
        if ( status != ERROR_SUCCESS ) {
            DebugBreak( );
            return L"";
        }

        if ( !result.empty( ) && ( result.back( ) == L'\0' ) ) {
            result.pop_back( );
        }
        return result;
    }

    [[maybe_unused]]
    bool SaveLastModified( std::wstring const& lastModified_ ) {
        if ( lastModified_.empty( ) ) {
            RegDeleteKeyValueW( HKEY_CURRENT_USER, RegistryKeyName, L"LastModified" );
            return true;
        }

        std::wstring lastModified { lastModified_ };
        while ( !lastModified.empty( ) ) {
            if ( iswspace( lastModified.back( ) ) ) {
                lastModified.resize( lastModified.size( ) - 1 );
            } else {
                break;
            }
        }

        DWORD   dataSize { static_cast<DWORD>( ( lastModified.size( ) + 1 ) * sizeof( wchar_t ) ) };
        LSTATUS status   { RegSetKeyValueW( HKEY_CURRENT_USER, RegistryKeyName, L"LastModified", REG_SZ, lastModified.c_str( ), dataSize ) };
        if ( status != ERROR_SUCCESS ) {
            std::wcerr << std::format( L"Failed to save Last-Modified value to registry: error {}\n", status );
            DebugBreak( );
            return false;
        }

        return true;
    }

    HttpResponse DownloadRssFeed( std::wstring const& url, std::wstring const& ifModifiedSince = { } ) {
        URL_COMPONENTS urlComp { sizeof( urlComp ), };
        urlComp.dwHostNameLength = ~0UL;
        urlComp.dwUrlPathLength  = ~0UL;
        if ( !WinHttpCrackUrl( url.c_str( ), 0, 0, &urlComp ) ) {
            DebugBreak( );
            throw std::runtime_error { "Failed to parse URL." };
        }

        std::wstring  host    { urlComp.lpszHostName, urlComp.dwHostNameLength };
        std::wstring  path    { urlComp.lpszUrlPath,  urlComp.dwUrlPathLength  };
        INTERNET_PORT port    { urlComp.nPort                                  };
        bool          isHttps { urlComp.nScheme == INTERNET_SCHEME_HTTPS       };

        DWORD lastError;
        BOOL  success;

        SetLastError( ERROR_SUCCESS );
        HINTERNETPtr hSession { WinHttpOpen( L"Zive RSS Fetcher/1.01", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0 ) };
        lastError = GetLastError( );
        if ( !hSession ) {
            DebugBreak( );
            throw std::runtime_error { "WinHttpOpen failed: error " + std::to_string( lastError ) };
        }

        SetLastError( ERROR_SUCCESS );
        HINTERNETPtr hConnect { WinHttpConnect( hSession.get( ), host.c_str( ), port, 0 ) };
        lastError = GetLastError( );
        if ( !hConnect ) {
            DebugBreak( );
            throw std::runtime_error { "WinHttpConnect failed: error " + std::to_string( lastError ) };
        }

        DWORD flags { isHttps ? WINHTTP_FLAG_SECURE : 0UL };
        SetLastError( ERROR_SUCCESS );
        HINTERNETPtr hRequest { WinHttpOpenRequest( hConnect.get( ), L"GET", path.c_str( ), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags ) };
        lastError = GetLastError( );
        if ( !hRequest ) {
            DebugBreak( );
            throw std::runtime_error { "WinHttpOpenRequest failed: error " + std::to_string( lastError ) };
        }

        if ( !ifModifiedSince.empty( ) ) {
            SetLastError( ERROR_SUCCESS );
            success   = WinHttpAddRequestHeaders( hRequest.get( ), std::wstring { L"If-Modified-Since: " + ifModifiedSince + L"\r\n" }.c_str( ), ~0UL, WINHTTP_ADDREQ_FLAG_ADD );
            lastError = GetLastError( );
            if ( !success ) {
                DebugBreak( );
                throw std::runtime_error { "WinHttpAddRequestHeaders failed: error " + std::to_string( lastError ) };
            }
        }

        SetLastError( ERROR_SUCCESS );
        success   = WinHttpSendRequest( hRequest.get( ), WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0 );
        lastError = GetLastError( );
        if ( !success ) {
            DebugBreak( );
            throw std::runtime_error { "Failed to send request: error " + std::to_string( lastError ) };
        }

        SetLastError( ERROR_SUCCESS );
        success   = WinHttpReceiveResponse( hRequest.get( ), nullptr );
        lastError = GetLastError( );
        if ( !success ) {
            DebugBreak( );
            throw std::runtime_error { "Failed to receive response: error " + std::to_string( lastError ) };
        }

        HttpResponse response;

        DWORD dwSize { sizeof( response.statusCode ) };
        SetLastError( ERROR_SUCCESS );
        success   = WinHttpQueryHeaders( hRequest.get( ), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &response.statusCode, &dwSize, WINHTTP_NO_HEADER_INDEX );
        lastError = GetLastError( );
        if ( !success ) {
            DebugBreak( );
            throw std::runtime_error { "Failed to get status code: error " + std::to_string( lastError ) };
        }

        DWORD cbLastModified { };
        SetLastError( ERROR_SUCCESS );
        success   = WinHttpQueryHeaders( hRequest.get( ), WINHTTP_QUERY_LAST_MODIFIED, WINHTTP_HEADER_NAME_BY_INDEX, nullptr, &cbLastModified, WINHTTP_NO_HEADER_INDEX );
        lastError = GetLastError( );
        if ( lastError == ERROR_INSUFFICIENT_BUFFER ) {
            std::vector<WCHAR> buffer( cbLastModified / sizeof( WCHAR ) );
        
            SetLastError( ERROR_SUCCESS );
            success   = WinHttpQueryHeaders( hRequest.get( ), WINHTTP_QUERY_LAST_MODIFIED, WINHTTP_HEADER_NAME_BY_INDEX, buffer.data( ), &cbLastModified, WINHTTP_NO_HEADER_INDEX );
            lastError = GetLastError( );
            if ( !success ) {
                DebugBreak( );
                throw std::runtime_error { "Failed to get Last-Modified header: error " + std::to_string( lastError ) };
            }

            if ( !buffer.empty( ) && ( buffer.back( ) == L'\0' ) ) {
                buffer.pop_back( );
            }
            response.lastModified.assign( buffer.data( ), buffer.size( ) );
        }

        if ( response.statusCode == 200 ) {
            DWORD bytesAvailable { };
            while ( WinHttpQueryDataAvailable( hRequest.get( ), &bytesAvailable ) && ( bytesAvailable > 0 ) ) {
                std::vector<BYTE> chunk( bytesAvailable );
                DWORD bytesRead { };

                SetLastError( ERROR_SUCCESS );
                success   = WinHttpReadData( hRequest.get( ), chunk.data( ), bytesAvailable, &bytesRead );
                lastError = GetLastError( );
                if ( !success ) {
                    DebugBreak( );
                    throw std::runtime_error { "Failed to read data: error " + std::to_string( lastError ) };
                }
                response.body.insert( response.body.end( ), chunk.begin( ), chunk.begin( ) + bytesRead );
            }
        }

        return response;
    }

    IXMLDOMDocument2Ptr ParseRssXmlDOM( std::vector<BYTE> const& xmlData ) {
        IXMLDOMDocument2Ptr pDoc;
        HRESULT hr;
    
        hr = CoCreateInstance( __uuidof( DOMDocument60 ), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS( &pDoc ) );
        if ( FAILED( hr ) ) {
            DebugBreak( );
            throw std::runtime_error { std::format( "Failed to create MSXML DOMDocument60: error 0x{:08X}", hr ) };
        }

        pDoc->put_async           ( VARIANT_FALSE );
        pDoc->put_resolveExternals( VARIANT_FALSE );
        pDoc->put_validateOnParse ( VARIANT_FALSE );
        pDoc->setProperty         ( _bstr_t { L"SelectionLanguage"   }, _variant_t { L"XPath" } );
        pDoc->setProperty         ( _bstr_t { L"SelectionNamespaces" }, _variant_t { L"xmlns:atom=\"http://www.w3.org/2005/Atom\"" } );

        IStreamPtr stream;
        {
            IStream* pStream { SHCreateMemStream( xmlData.data( ), static_cast<UINT>( xmlData.size( ) ) ) };
            if ( !pStream ) {
                DebugBreak( );
                throw std::runtime_error { "Failed to create memory stream." };
            }
            stream.Attach( pStream );
            if ( !stream ) {
                DebugBreak( );
                throw std::runtime_error { "Failed to attach memory stream." };
            }
        }

        VARIANT_BOOL isSuccessful { VARIANT_FALSE };
        hr = pDoc->load( _variant_t { (IStream*) stream }, &isSuccessful );
        if ( FAILED( hr ) || ( isSuccessful != VARIANT_TRUE ) ) {
            IXMLDOMParseErrorPtr pError;
            if ( SUCCEEDED( pDoc->get_parseError( &pError ) ) && pError ) {
                std::wstring errStr;
                BSTR         reason { };

                hr = pError->get_reason( &reason );
                if ( SUCCEEDED( hr ) && reason ) {
                    errStr.assign( reason, SysStringLen( reason ) );
                    SysFreeString( reason );
                } else {
                    errStr = L"Unknown parse error";
                }
                DebugBreak( );
                throw std::runtime_error { "Failed to parse XML: " + WStringToUtf8String( errStr ) };
            }
            DebugBreak( );
            throw std::runtime_error { std::format( "Failed to parse XML into DOM: error 0x{:08X}", hr ) };
        }

        return pDoc;
    }

    __pragma( warning( suppress: 4100 ) )
    void SaveRssToFile( HttpResponse const& response ) {
#if !defined DEBUG_MODE
        DWORD lastError;
        BOOL  success;

        SYSTEMTIME stTimestamp;
        if ( !response.lastModified.empty( ) ) {
            SaveLastModified( response.lastModified );
            stTimestamp = HttpDateToSystemTime( response.lastModified );
        } else {
            std::wcerr << L"Warning: No Last-Modified: header in response. Using current time for filename.\n";
            GetSystemTime( &stTimestamp );
        }

        tm tmTimestamp { SystemTimeToTm( stTimestamp ) };

        wchar_t wchTimeBuf[35] { };
        std::wcsftime( wchTimeBuf, _countof( wchTimeBuf ), L"%Y\\%m\\%d\\%Y-%m-%dT%H-%M-%S.rss", &tmTimestamp );

        std::wstring wFileName { wchTimeBuf };

        SetLastError( ERROR_SUCCESS );
        HANDLEPtr hFile { CreateFileW( wFileName.c_str( ), FILE_GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr ) };
        lastError = GetLastError( );
        if ( hFile.get( ) == INVALID_HANDLE_VALUE ) {
            DebugBreak( );
            throw std::runtime_error { std::format( "Failed to open file to set timestamp: error {}", lastError ) };
        }

        DWORD bytesWritten;
        SetLastError( ERROR_SUCCESS );
        success   = WriteFile( hFile.get( ), response.body.data( ), static_cast<DWORD>( response.body.size( ) ), &bytesWritten, nullptr );
        lastError = GetLastError( );
        if ( !success ) {
            DebugBreak( );
            throw std::runtime_error { std::format( "WriteFile failed: error {}", lastError ) };
        }
        if ( bytesWritten != response.body.size( ) ) {
            DebugBreak( );
            throw std::runtime_error { std::format( "WriteFile wrote {} bytes, expected {}", bytesWritten, response.body.size( ) ) };
        }

        FILETIME ftTimestamp;
        SetLastError( ERROR_SUCCESS );
        success   = SystemTimeToFileTime( &stTimestamp, &ftTimestamp );
        lastError = GetLastError( );
        if ( !success ) {
            DebugBreak( );
            std::wcerr << std::format( L"Couldn't convert SYSTEMTIME to FILETIME: error {}\n", lastError );
        } else {
            SetLastError( ERROR_SUCCESS );
            success   = SetFileTime( hFile.get( ), nullptr, &ftTimestamp, &ftTimestamp );
            lastError = GetLastError( );
            if ( !success ) {
                DebugBreak( );
                std::wcerr << std::format( L"Couldn't set file time: error {}\n", lastError );
            }
        }
#endif // defined DEBUG_MODE
    }

}

IXMLDOMNodePtr GetNode( IXMLDOMNodePtr const& parent, std::wstring const& xpath ) {
    IXMLDOMNodePtr node;
    HRESULT hr { parent->selectSingleNode( _bstr_t { xpath.c_str( ) }, &node ) };
    if ( FAILED( hr ) ) {
        DebugBreak( );
        throw std::runtime_error { std::format( "Failed to select node '{}': error 0x{:08X}", WStringToUtf8String( xpath ), hr ) };
    }
    return node;
}

std::wstring GetNodeText( IXMLDOMNodePtr const& node ) {
    BSTR text;
    HRESULT hr { node->get_text( &text ) };
    if ( FAILED( hr ) ) {
        DebugBreak( );
        throw std::runtime_error { std::format( "Failed to get text for node: error 0x{:08X}", hr ) };
    }
    if ( !text ) {
        return { };
    }

    std::wstring result( text, SysStringLen( text ) );
    SysFreeString( text );
    return result;
}

std::wstring GetNodeText( IXMLDOMNodePtr const& parent, std::wstring const& xpath ) {
    IXMLDOMNodePtr node { GetNode( parent, xpath ) };
    if ( !node ) {
        DebugBreak( );
        throw std::runtime_error { std::format( "Node '{}' not found.", WStringToUtf8String( xpath ) ) };
    }

    return GetNodeText( node );
}

std::wstring GetOptionalNodeText( IXMLDOMNodePtr const& parent, std::wstring const& xpath ) {
    if ( !parent ) {
        return { };
    }

    IXMLDOMNodePtr node;
    HRESULT hr { parent->selectSingleNode( _bstr_t { xpath.c_str( ) }, &node ) };
    return ( SUCCEEDED( hr ) && node ) ? GetNodeText( node ) : std::wstring { };
}

bool ProcessFeedData( IXMLDOMDocument2Ptr const& doc ) {
    HRESULT hr;

    IXMLDOMElementPtr feedElement;
    hr = doc->get_documentElement( &feedElement );
    if ( FAILED( hr ) ) {
        DebugBreak( );
        std::wcerr << std::format( L"Failed to get XML document element: error 0x{:08X}\n", hr );
        return false;
    }

    IXMLDOMNodePtr feedNode { feedElement };
    if ( !feedNode ) {
        DebugBreak( );
        std::wcerr << L"Failed to get feed node from document element.\n";
        return false;
    }

    try {
        pWeatherFeed = new WeatherFeed { feedNode };
        std::wcout << L"Feed last updated at " << pWeatherFeed->updated << L"\n";
    }
    catch ( std::exception const& e ) {
        DebugBreak( );
        std::wcerr << L"Error processing weather feed: " << Utf8StringToWString( e.what( ) ) << L"\n";
        return false;
    }

    return true;
}

std::vector<Warning> GetWarnings( IXMLDOMNodePtr const& parent ) {
    std::vector<Warning> warnings;

    IXMLDOMNodeListPtr nodeList;
    HRESULT hr { parent->selectNodes( _bstr_t { L"atom:entry[atom:category[@term=\"Warnings and Watches\"]]" }, &nodeList ) };
    if ( FAILED( hr ) ) {
        DebugBreak( );
        throw std::runtime_error { std::format( "Failed to select watches and warnings nodes: error 0x{:08X}", hr ) };
    }

    long length { };
    hr = nodeList->get_length( &length );
    if ( FAILED( hr ) ) {
        DebugBreak( );
        throw std::runtime_error { std::format( "Failed to get watches and warnings node list length: error 0x{:08X}", hr ) };
    }
    for ( long i { }; i < length; ++i ) {
        IXMLDOMNodePtr node;
        hr = nodeList->get_item( i, &node );
        if ( FAILED( hr ) || !node ) {
            DebugBreak( );
            throw std::runtime_error { std::format( "Failed to get watches and warnings node at index {}: error 0x{:08X}", i, hr ) };
        }
        warnings.emplace_back( Warning { node } );
    }

    if ( ( warnings.size( ) == 1 ) && ( warnings.front( ).summary.find( L"No watches or warnings in effect" ) != std::wstring::npos ) ) {
        warnings.clear( );
    }

    return warnings;
}

std::vector<Forecast> GetForecasts( IXMLDOMNodePtr const& parent ) {
    std::vector<Forecast> forecasts;

    IXMLDOMNodeListPtr nodeList;
    HRESULT hr { parent->selectNodes( _bstr_t { L"atom:entry[atom:category[@term=\"Weather Forecasts\"]]" }, &nodeList ) };
    if ( FAILED( hr ) ) {
        DebugBreak( );
        throw std::runtime_error { std::format( "Failed to select weather forecast nodes: error 0x{:08X}", hr ) };
    }

    long length { };
    hr = nodeList->get_length( &length );
    if ( FAILED( hr ) ) {
        DebugBreak( );
        throw std::runtime_error { std::format( "Failed to get weather forecast node list length: error 0x{:08X}", hr ) };
    }
    for ( long i { }; i < length; ++i ) {
        IXMLDOMNodePtr node;
        hr = nodeList->get_item( i, &node );
        if ( FAILED( hr ) || !node ) {
            DebugBreak( );
            throw std::runtime_error { std::format( "Failed to get weather forecast node at index {}: error 0x{:08X}", i, hr ) };
        }
        forecasts.emplace_back( Forecast { node } );
    }

    return forecasts;
}

int main( ) {
    SetConsoleOutputCP( CP_UTF8 );

    HRESULT hr { CoInitializeEx( nullptr, COINIT_MULTITHREADED ) };
    if ( FAILED( hr ) ) {
        std::wcerr << std::format( L"Failed to initialize COM: error 0x{:08X}\n", hr );
        DebugBreak( );
        return 1;
    }

    int exitCode { };
    try {
        std::wstring lastModified;
#if !defined DEBUG_MODE
        lastModified = GetLastModified( );
#endif // !defined DEBUG_MODE
        HttpResponse response { DownloadRssFeed( FeedUrl, lastModified ) };
        if ( response.statusCode == HTTP_STATUS_OK ) {
            std::wcout << L"Feed updated at " << response.lastModified << L".\n";
            SaveRssToFile( response );

            IXMLDOMDocument2Ptr doc { ParseRssXmlDOM( response.body ) };
            if ( doc && ProcessFeedData( doc ) && pWeatherFeed ) {
                try {
                    SaveWeatherFeedToDatabase( InitializeDatabase( DatabaseFileName ), pWeatherFeed );
                } catch ( std::exception const& e ) {
                    DebugBreak( );
                    std::wcerr << L"Database error: " << e.what( ) << L"\n";
                    exitCode = 2;
                }
            } else {
                exitCode = 4;
            }
        } else if ( response.statusCode == HTTP_STATUS_NOT_MODIFIED ) {
            std::wcout << L"Feed not modified since last fetch.\n";
        } else {
            DebugBreak( );
            std::wcerr << std::format( L"Failed to fetch feed: HTTP status code {}\n", response.statusCode );
            exitCode = 5;
        }
    }
    catch ( std::exception const& e ) {
        DebugBreak( );
        std::wcerr << L"Error: " << e.what( ) << L"\n";
        exitCode = 6;
    }

    delete pWeatherFeed;
    pWeatherFeed = nullptr;

    CoUninitialize( );

    return exitCode;
}
