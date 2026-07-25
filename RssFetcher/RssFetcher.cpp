#include "pch.h"

//================================================
// Data types
//================================================

struct HttpResponse {
    std::wstring      lastModified;
    std::vector<BYTE> body;
    DWORD             statusCode   { };
};

class InternetHandleDeleter {

public:

    void operator( )( HINTERNET h ) const {
        if ( h ) {
            WinHttpCloseHandle( h );
        }
    }

};

//================================================
// Type aliases
//================================================

_COM_SMARTPTR_TYPEDEF( IXMLDOMDocument2, __uuidof( IXMLDOMDocument2 ) );

using HINTERNETPtr = std::unique_ptr<void, InternetHandleDeleter>;

namespace {

    //================================================
    // Constants
    //================================================

    std::wstring const RegistryKey   { L"SOFTWARE\\Zive Technology Research\\RssFetcher" };
    std::wstring const RegistryValue { L"LastModified" };

    //================================================
    // Functions
    //================================================

    std::string WStringToUtf8String( std::wstring const& wstr ) {
        if ( wstr.empty( ) ) {
            return { };
        }

        DWORD lastError;

        SetLastError( ERROR_SUCCESS );
        int sizeNeeded { WideCharToMultiByte( CP_UTF8, 0, wstr.data( ), static_cast<int>( wstr.size( ) ), nullptr, 0, nullptr, nullptr ) };
        lastError = GetLastError( );
        if ( sizeNeeded <= 0 ) {
            throw std::runtime_error { std::format( "WideCharToMultiByte failed to calculate string size: error {}", lastError ) };
        }

        std::string result( static_cast<size_t>( sizeNeeded ), 0 );

        SetLastError( ERROR_SUCCESS );
        int convertedLength { WideCharToMultiByte( CP_UTF8, 0, wstr.data( ), static_cast<int>( wstr.size( ) ), result.data( ), sizeNeeded, nullptr, nullptr ) };
        lastError = GetLastError( );
        if ( convertedLength <= 0 ) {
            throw std::runtime_error { std::format( "WideCharToMultiByte failed to convert string: error {}", lastError ) };
        }

        return result;
    }

#if 0
    std::wstring Utf8StringToWString( std::string const& utf8Str ) {
        if ( utf8Str.empty( ) ) {
            return { };
        }

        DWORD lastError;

        SetLastError( ERROR_SUCCESS );
        int sizeNeeded { MultiByteToWideChar( CP_UTF8, 0, utf8Str.data( ), static_cast<int>( utf8Str.size( ) ), nullptr, 0 ) };
        lastError = GetLastError( );
        if ( sizeNeeded <= 0 ) {
            throw std::runtime_error { std::format( "MultiByteToWideChar failed to calculate string size: error {}", lastError ) };
        }

        std::wstring result( static_cast<size_t>( sizeNeeded ), '\0' );
        SetLastError( ERROR_SUCCESS );
        int convertedLength { MultiByteToWideChar( CP_UTF8, 0, utf8Str.data( ), static_cast<int>( utf8Str.size( ) ), result.data( ), sizeNeeded ) };
        lastError = GetLastError( );
        if ( convertedLength <= 0 ) {
            throw std::runtime_error { std::format( "MultiByteToWideChar failed to convert string: error {}", lastError ) };
        }

        return result;
    }
#endif // 0

    SYSTEMTIME HttpDateToSystemTime( std::wstring const& httpDate ) {
        if ( httpDate.empty( ) ) {
            return { };
        }

        SYSTEMTIME sysTime;
        BOOL success;
        DWORD lastError;

        SetLastError( ERROR_SUCCESS );
        success   = WinHttpTimeToSystemTime( httpDate.c_str( ), &sysTime );
        lastError = GetLastError( );
        if ( !success ) {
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

#if 0
    bool SetFileLastModifiedTime( std::wstring const& filePath, SYSTEMTIME const& sysTime ) {
        BOOL success;
        DWORD lastError;

        FILETIME ft;
        SetLastError( ERROR_SUCCESS );
        success   = SystemTimeToFileTime( &sysTime, &ft );
        lastError = GetLastError( );
        if ( !success ) {
            std::cerr << std::format( "SystemTimeToFileTime failed: error {}", lastError );
            return false;
        }

        HANDLE hFile;
        SetLastError( ERROR_SUCCESS );
        hFile     = CreateFileW( filePath.c_str( ), FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr );
        lastError = GetLastError( );
        if ( hFile == INVALID_HANDLE_VALUE ) {
            std::cerr << std::format( "Failed to open file to set timestamp: error {}", lastError );
            return false;
        }

        SetLastError( ERROR_SUCCESS );
        success   = SetFileTime( hFile, &ft, &ft, &ft );
        lastError = GetLastError( );

        CloseHandle( hFile );

        if ( !success ) {
            std::cerr << std::format( "SetFileTime failed: error {}", lastError );
            return false;
        }

        return true;
    }
#endif // 0

    std::wstring GetLastModified( ) {
        DWORD dataSize { };
        LSTATUS status;

        // First call to determine the required buffer size
        status = RegGetValueW( HKEY_CURRENT_USER, RegistryKey.c_str( ), RegistryValue.c_str( ), RRF_RT_REG_SZ, nullptr, nullptr, &dataSize );
        if ( ( status != ERROR_SUCCESS ) || ( dataSize == 0 ) ) {
            return L"";
        }

        // Allocate string space (dataSize is in bytes, resize takes character count)
        std::wstring result( dataSize / sizeof( wchar_t ), L'\0' );

        // Second call to actually retrieve the data
        status = RegGetValueW( HKEY_CURRENT_USER, RegistryKey.c_str( ), RegistryValue.c_str( ), RRF_RT_REG_SZ, nullptr, &result[0], &dataSize );
        if ( status == ERROR_SUCCESS ) {
            if ( !result.empty( ) && ( result.back( ) == L'\0' ) ) {
                result.pop_back( );
            }
            return result;
        }

        return L"";
    }

    bool SaveLastModified( std::wstring const& lastModified ) {
        if ( lastModified.empty( ) ) {
            RegDeleteValueW( HKEY_CURRENT_USER, ( RegistryKey + L"\\" + RegistryValue ).c_str( ) );
            return true;
        }

        DWORD   dataSize { static_cast<DWORD>( ( lastModified.size( ) + 1 ) * sizeof( wchar_t ) ) };
        LSTATUS status   { RegSetKeyValueW( HKEY_CURRENT_USER, RegistryKey.c_str( ), RegistryValue.c_str( ), REG_SZ, lastModified.c_str( ), dataSize ) };
        if ( status != ERROR_SUCCESS ) {
            std::cerr << std::format( "Failed to save Last-Modified value to registry: error {}", status );
            return false;
        }
        return true;
    }

    std::wstring GetNodeText( IXMLDOMNode* node ) {
        BSTR text;
        HRESULT hr;
        
        hr = node->get_text( &text );
        if ( FAILED( hr ) || !text ) {
            throw std::runtime_error { std::format( "Failed to get text for node: error {:#010x}", hr ) };
        }

        std::wstring result( text, SysStringLen( text ) );
        SysFreeString( text );
        return result;
    }

#if 0
    std::wstring GetNodeText( IXMLDOMNode* parent, std::wstring const& xpath ) {
        IXMLDOMNodePtr node;
        HRESULT hr;

        hr = parent->selectSingleNode( _bstr_t { xpath.c_str( ) }, &node );
        if ( FAILED( hr ) || !node ) {
            throw std::runtime_error { std::format( "Failed to select node '{}': error {:#010x}", WStringToUtf8String( xpath ), hr ) };
        }
        return GetNodeText( node );
    }
#endif // 0

    HttpResponse DownloadRssFeed( std::wstring const& url, std::wstring const& ifModifiedSince = { } ) {
        URL_COMPONENTS urlComp { sizeof( urlComp ), };
        urlComp.dwHostNameLength = ~0UL;
        urlComp.dwUrlPathLength  = ~0UL;
        if ( !WinHttpCrackUrl( url.c_str( ), 0, 0, &urlComp ) ) {
            throw std::runtime_error { "Failed to parse URL." };
        }

        std::wstring  host      { urlComp.lpszHostName, urlComp.dwHostNameLength };
        std::wstring  path      { urlComp.lpszUrlPath,  urlComp.dwUrlPathLength  };
        INTERNET_PORT port      { urlComp.nPort };
        bool          isHttps   { urlComp.nScheme == INTERNET_SCHEME_HTTPS };
        DWORD         lastError;
        BOOL          success;

        SetLastError( ERROR_SUCCESS );
        HINTERNETPtr hSession { WinHttpOpen( L"Zive RSS Fetcher/1.01", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0 ) };
        lastError = GetLastError( );
        if ( !hSession ) {
            throw std::runtime_error { "WinHttpOpen failed: error " + std::to_string( lastError ) };
        }

        SetLastError( ERROR_SUCCESS );
        HINTERNETPtr hConnect { WinHttpConnect( hSession.get( ), host.c_str( ), port, 0 ) };
        lastError = GetLastError( );
        if ( !hConnect ) {
            throw std::runtime_error { "WinHttpConnect failed: error " + std::to_string( lastError ) };
        }

        DWORD flags { isHttps ? WINHTTP_FLAG_SECURE : 0UL };
        SetLastError( ERROR_SUCCESS );
        HINTERNETPtr hRequest { WinHttpOpenRequest( hConnect.get( ), L"GET", path.c_str( ), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags ) };
        lastError = GetLastError( );
        if ( !hRequest ) {
            throw std::runtime_error { "WinHttpOpenRequest failed: error " + std::to_string( lastError ) };
        }

        if ( !ifModifiedSince.empty( ) ) {
            SetLastError( ERROR_SUCCESS );
            success   = WinHttpAddRequestHeaders( hRequest.get( ), std::wstring { L"If-Modified-Since: " + ifModifiedSince + L"\r\n" }.c_str( ), ~0UL, WINHTTP_ADDREQ_FLAG_ADD );
            lastError = GetLastError( );
            if ( !success ) {
                throw std::runtime_error { "WinHttpAddRequestHeaders failed: error " + std::to_string( lastError ) };
            }
        }

        SetLastError( ERROR_SUCCESS );
        success   = WinHttpSendRequest( hRequest.get( ), WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0 );
        lastError = GetLastError( );
        if ( !success ) {
            throw std::runtime_error { "Failed to send request: error " + std::to_string( lastError ) };
        }

        SetLastError( ERROR_SUCCESS );
        success   = WinHttpReceiveResponse( hRequest.get( ), nullptr );
        lastError = GetLastError( );
        if ( !success ) {
            throw std::runtime_error { "Failed to receive response: error " + std::to_string( lastError ) };
        }

        HttpResponse response;

        DWORD dwSize { sizeof( response.statusCode ) };
        SetLastError( ERROR_SUCCESS );
        success   = WinHttpQueryHeaders( hRequest.get( ), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &response.statusCode, &dwSize, WINHTTP_NO_HEADER_INDEX );
        lastError = GetLastError( );
        if ( !success ) {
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
            throw std::runtime_error { std::format( "Failed to create MSXML DOMDocument60: error {:#010x}", hr ) };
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
                throw std::runtime_error { "Failed to create memory stream." };
            }
            stream.Attach( pStream );
            if ( !stream ) {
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
                throw std::runtime_error { "Failed to parse XML: " + WStringToUtf8String( errStr ) };
            }
            throw std::runtime_error { std::format( "Failed to parse XML into DOM: error {:#010x}", hr ) };
        }

        return pDoc;
    }

    void ProcessFeedData( IXMLDOMDocument2Ptr const& doc ) {
        HRESULT hr;
    
        IXMLDOMElementPtr feedElement;
        hr = doc->get_documentElement( &feedElement );
        if ( FAILED( hr ) ) {
            throw std::runtime_error { std::format( "Failed to get XML document element: error {:#010x}", hr ) };
        }

        IXMLDOMNodePtr updatedNode;
        hr = feedElement->selectSingleNode( _bstr_t { L"atom:updated" }, &updatedNode );
        if ( FAILED( hr ) ) {
            throw std::runtime_error { std::format( "Finding <updated> node in XML failed: error {:#010x}", hr ) };
        }
        if ( !updatedNode ) {
            throw std::runtime_error { "No <updated> node found in XML." };
        }
        std::wcout << L"Feed downloaded successfully; last updated: " << GetNodeText( updatedNode ) << L"\n";
    }

}

int main( ) {
    SetConsoleOutputCP( CP_UTF8 );

    HRESULT hr { CoInitializeEx( nullptr, COINIT_MULTITHREADED ) };
    if ( FAILED( hr ) ) {
        std::cerr << std::format( "Failed to initialize COM: error {:#010x}\n", hr );
        return 1;
    }

    int exitCode { };
    try {
        std::wstring lastModified { GetLastModified( ) };
        HttpResponse response     { DownloadRssFeed( L"https://weather.gc.ca/rss/weather/49.174_-122.828_e.xml", lastModified ) };

        if ( response.statusCode == 200 ) {
            DWORD lastError;
            BOOL  success;

            SYSTEMTIME stTimestamp;
            if ( !response.lastModified.empty( ) ) {
                SaveLastModified( response.lastModified );
                stTimestamp = HttpDateToSystemTime( response.lastModified );
            } else {
                std::cerr << "Warning: No Last-Modified: header in response. Using current time for filename.\n";
                GetSystemTime( &stTimestamp );
            }

            tm tmTimestamp { SystemTimeToTm( stTimestamp ) };

            wchar_t wchTimeBuf[21] { };
            std::wcsftime( wchTimeBuf, _countof( wchTimeBuf ), L"%Y-%m-%dT%H-%M-%S", &tmTimestamp );

            std::wstring wFileName { wchTimeBuf + std::wstring { L".rss" } };

            FILETIME ftTimestamp;
            SetLastError( ERROR_SUCCESS );
            success   = SystemTimeToFileTime( &stTimestamp, &ftTimestamp );
            lastError = GetLastError( );
            if ( !success ) {
                throw std::runtime_error { std::format( "SystemTimeToFileTime failed: error {}", lastError ) };
            }

            HANDLE hFile { };
            SetLastError( ERROR_SUCCESS );
            hFile     = CreateFileW( wFileName.c_str( ), FILE_GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr );
            lastError = GetLastError( );
            if ( hFile == INVALID_HANDLE_VALUE ) {
                throw std::runtime_error { std::format( "Failed to open file to set timestamp: error {}", lastError ) };
            }

            DWORD bytesWritten;
            SetLastError( ERROR_SUCCESS );
            success   = WriteFile( hFile, response.body.data( ), static_cast<DWORD>( response.body.size( ) ), &bytesWritten, nullptr );
            lastError = GetLastError( );
            if ( !success ) {
                throw std::runtime_error { std::format( "WriteFile failed: error {}", lastError ) };
            }
            if ( bytesWritten != response.body.size( ) ) {
                throw std::runtime_error { std::format( "WriteFile wrote {} bytes, expected {}", bytesWritten, response.body.size( ) ) };
            }

            SetLastError( ERROR_SUCCESS );
            success   = SetFileTime( hFile, nullptr, &ftTimestamp, &ftTimestamp );
            lastError = GetLastError( );
            if ( !success ) {
                std::cerr << std::format( "Couldn't set file time: error {}", lastError );
            }

            CloseHandle( hFile );

            IXMLDOMDocument2Ptr doc { ParseRssXmlDOM( response.body ) };
            if ( doc ) {
                ProcessFeedData( doc );
            } else {
                exitCode = 1;
            }
        } else if ( response.statusCode == 304 ) {
            std::cout << "Feed not modified since last fetch.\n";
        } else {
            std::cerr << std::format( "Failed to fetch feed: HTTP status code {}\n", response.statusCode );
            exitCode = 1;
        }
    }
    catch ( std::exception const& e ) {
        std::cerr << "Error: " << e.what( ) << "\n";
        exitCode = 1;
    }

    CoUninitialize( );

    return exitCode;
}
