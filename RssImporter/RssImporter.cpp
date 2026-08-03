#include "pch.h"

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
    // Constants
    //================================================

    wchar_t const* DatabaseFileName { L"F:\\IceKarma\\Weather\\weather_data.sqlite" };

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

    std::vector<BYTE> ReadFileToVector( std::wstring const& filePath ) {
        DWORD lastError;
        BOOL  success;

        SetLastError( ERROR_SUCCESS );
        HANDLEPtr hFile { CreateFileW( filePath.c_str( ), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr ) };
        lastError = GetLastError( );
        if ( hFile.get( ) == INVALID_HANDLE_VALUE ) {
            DebugBreak( );
            throw std::runtime_error { std::format( "Failed to open file: error {}", lastError ) };
        }

        LARGE_INTEGER fileSize;
        SetLastError( ERROR_SUCCESS );
        success   = GetFileSizeEx( hFile.get( ), &fileSize );
        lastError = GetLastError( );
        if ( !success ) {
            DebugBreak( );
            throw std::runtime_error { std::format( "Failed to get file size: error {}", lastError ) };
        }

        std::vector<BYTE> buffer( static_cast<size_t>( fileSize.QuadPart ) );
        if ( buffer.empty( ) ) {
            return buffer;
        }

        DWORD bytesRead;
        SetLastError( ERROR_SUCCESS );
        success   = ReadFile( hFile.get( ), buffer.data( ), static_cast<DWORD>( buffer.size( ) ), &bytesRead, nullptr );
        lastError = GetLastError( );
        if ( !success ) {
            DebugBreak( );
            throw std::runtime_error { std::format( "Failed to read file: error {}", lastError ) };
        }
        if ( bytesRead != buffer.size( ) ) {
            DebugBreak( );
            throw std::runtime_error { std::format( "ReadFile read {} bytes, expected {}", bytesRead, buffer.size( ) ) };
        }

        return buffer;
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
        std::wcerr << L"Error processing weather feed: " << Utf8StringToWString( e.what( ) ).c_str( ) << L"\n";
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

int wmain( int argc, wchar_t* argv[] ) {
    SetConsoleOutputCP( CP_UTF8 );

    if ( argc < 2 ) {
        std::wcerr << L"Usage: " << ( argc > 0 ? argv[0] : L"RssFileImporter.exe" ) << L" <path_to_xml_file>\n";
        return 1;
    }

    std::wstring xmlFilePath { argv[1] };

    std::cout << "Initializing COM...\n";
    HRESULT hr { CoInitializeEx( nullptr, COINIT_MULTITHREADED ) };
    if ( FAILED( hr ) ) {
        std::cerr << std::format( "Failed to initialize COM: error 0x{:08X}\n", hr );
        DebugBreak( );
        return 11;
    }

    int exitCode { };
    try {
        std::wcout << L"Reading RSS feed XML from file: " << xmlFilePath << L"...\n";
        std::vector<BYTE> xmlData { ReadFileToVector( xmlFilePath ) };

        std::wcout << L"Parsing RSS feed XML...\n";
        IXMLDOMDocument2Ptr doc { ParseRssXmlDOM( xmlData ) };
        
        if ( doc && ProcessFeedData( doc ) && pWeatherFeed ) {
            try {
                std::wcout << L"Saving feed data to database " << DatabaseFileName << L"...\n";
                Sqlite3Ptr db { InitializeDatabase( DatabaseFileName ) };
                SaveWeatherFeedToDatabase( db, pWeatherFeed );
                std::wcout << L"Successfully stored feed data in database.\n";
                exitCode = 0;
            } catch ( std::exception const& e ) {
                DebugBreak( );
                std::cerr << "Database error: " << e.what( ) << "\n";
                exitCode = 12;
            }
        } else {
            exitCode = 13;
        }
    }
    catch ( std::exception const& e ) {
        DebugBreak( );
        std::cerr << "Error: " << e.what( ) << "\n";
        exitCode = 15;
    }

    delete pWeatherFeed;
    pWeatherFeed = nullptr;

    CoUninitialize( );

    return exitCode;
}