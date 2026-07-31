#pragma once

#include "sqlite3.h"

//================================================
// HandleDeleter
//================================================

class HandleDeleter {

public:

    void operator( )( HANDLE h ) const {
        if ( h && h != INVALID_HANDLE_VALUE ) {
            CloseHandle( h );
        }
    }

};

using HANDLEPtr = std::unique_ptr<std::remove_pointer_t<HANDLE>, HandleDeleter>;

//================================================
// InternetHandleDeleter
//================================================

class InternetHandleDeleter {

public:

    void operator( )( HINTERNET h ) const {
        if ( h ) {
            WinHttpCloseHandle( h );
        }
    }

};

using HINTERNETPtr = std::unique_ptr<std::remove_pointer_t<HINTERNET>, InternetHandleDeleter>;

//================================================
// Sqlite3Deleter
//================================================

class Sqlite3Deleter {

public:

    void operator( )( sqlite3* db ) const {
        if ( db ) {
            sqlite3_close_v2( db );
        }
    }

};

using Sqlite3Ptr = std::unique_ptr<sqlite3, Sqlite3Deleter>;

//================================================
// Sqlite3StmtDeleter
//================================================

class Sqlite3StmtDeleter {

public:

    void operator( )( sqlite3_stmt* stmt ) const {
        if ( stmt ) {
            sqlite3_finalize( stmt );
        }
    }

};

using Sqlite3StmtPtr = std::unique_ptr<sqlite3_stmt, Sqlite3StmtDeleter>;
