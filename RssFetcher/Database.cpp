#include "pch.h"

#pragma warning( disable: 4514 ) // C4514: 'function' : unreferenced inline function has been removed

#include "Deleters.h"
#include "Weather.h"
#include "Database.h"

namespace {

    void ExecuteSql( Sqlite3Ptr const& db, std::wstring const& sql ) {
        int rc;

        sqlite3_stmt* stmtRaw { };
        rc = sqlite3_prepare16_v2( db.get( ), sql.c_str( ), -1, &stmtRaw, nullptr );
        Sqlite3StmtPtr stmt { stmtRaw };
        if ( rc != SQLITE_OK ) {
            DebugBreak( );
            throw std::runtime_error { std::format( "Failed to prepare SQL: error {}", rc ) };
        }

        rc = sqlite3_step( stmt.get( ) );
        if ( ( rc != SQLITE_DONE ) && ( rc != SQLITE_ROW ) ) {
            DebugBreak( );
            throw std::runtime_error { std::format( "Failed to execute SQL: error {}", rc ) };
        }
    }

    // Validates a duplicate insertion in Debug mode. Throws if the summary text changed.
#if defined _DEBUG
    void VerifyDuplicate( Sqlite3Ptr const& db, std::wstring const& table, std::wstring const& id, std::wstring const& newSummary ) {
        std::wstring const verifySql { std::format( L"SELECT Summary FROM {} WHERE Id = ?;", table ) };

        sqlite3_stmt* stmtRaw { };
        if ( sqlite3_prepare16_v2( db.get( ), verifySql.c_str( ), -1, &stmtRaw, nullptr ) == SQLITE_OK ) {
            Sqlite3StmtPtr stmt { stmtRaw };
            sqlite3_bind_text16( stmt.get( ), 1, id.c_str( ), -1, SQLITE_STATIC );

            if ( sqlite3_step( stmt.get( ) ) == SQLITE_ROW ) {
                auto const* existingSummary { reinterpret_cast<wchar_t const*>( sqlite3_column_text16( stmt.get( ), 0 ) ) };
                if ( existingSummary && newSummary != existingSummary ) {
                    std::wcerr << L"WARNING: Duplicate ID found but text changed for " << id << L"\n";
                    DebugBreak( );
                }
            }
        }
    }
#else // !defined _DEBUG
    __forceinline void VerifyDuplicate( Sqlite3Ptr const&, std::wstring const&, std::wstring const&, std::wstring const& ) {
        /*empty*/
    }
#endif // defined _DEBUG

}

Sqlite3Ptr InitializeDatabase( std::wstring const& dbPath ) {
    int rc;

    sqlite3* dbRaw { };
    rc = sqlite3_open16( dbPath.c_str( ), &dbRaw );
    Sqlite3Ptr db { dbRaw };
    if ( rc != SQLITE_OK ) {
        DebugBreak( );
        throw std::runtime_error { std::format( "Failed to open SQLite database: error {}", rc ) };
    }

    ExecuteSql( db,
        L"CREATE TABLE IF NOT EXISTS CurrentConditions ("
            L"Id TEXT PRIMARY KEY, "
            L"Updated TEXT, "
            L"Published TEXT, "
            L"Summary TEXT"
        L");"
    );
    ExecuteSql( db,
        L"CREATE TABLE IF NOT EXISTS Warnings ("
            L"Id TEXT PRIMARY KEY, "
            L"Updated TEXT, "
            L"Published TEXT, "
            L"Title TEXT, "
            L"Summary TEXT, "
            L"Impact TEXT, "
            L"Confidence TEXT"
        L");"
    );
    ExecuteSql( db,
        L"CREATE TABLE IF NOT EXISTS Forecasts ("
            L"Id TEXT PRIMARY KEY, "
            L"Title TEXT, "
            L"Updated TEXT, "
            L"Published TEXT, "
            L"Summary TEXT, "
            L"Date TEXT, "
            L"DayOfWeek TEXT, "
            L"IsDaytime INTEGER"
        L");"
    );

    return db;
}

void SaveWeatherFeedToDatabase( Sqlite3Ptr const& db, WeatherFeed const* feed ) {
    ExecuteSql( db, L"BEGIN TRANSACTION;" );

    try {
        // --- 1. Current Conditions ---
        if ( !feed->currentConditions.id.empty( ) ) {
            sqlite3_stmt* stmtRaw { };
            int rc { sqlite3_prepare16_v2( db.get( ), L"INSERT INTO CurrentConditions (Id, Updated, Published, Summary) VALUES (?, ?, ?, ?);", -1, &stmtRaw, nullptr ) };
            Sqlite3StmtPtr stmt { stmtRaw };
            if ( rc != SQLITE_OK ) throw std::runtime_error { std::format( "Failed to prepare CurrentConditions INSERT: error {}", rc ) };

            sqlite3_bind_text16( stmt.get( ), 1, feed->currentConditions.id       .c_str( ), -1, SQLITE_STATIC );
            sqlite3_bind_text16( stmt.get( ), 2, feed->currentConditions.updated  .c_str( ), -1, SQLITE_STATIC );
            sqlite3_bind_text16( stmt.get( ), 3, feed->currentConditions.published.c_str( ), -1, SQLITE_STATIC );
            sqlite3_bind_text16( stmt.get( ), 4, feed->currentConditions.summary  .c_str( ), -1, SQLITE_STATIC );

            rc = sqlite3_step( stmt.get( ) );
            if ( ( rc == SQLITE_CONSTRAINT ) || ( rc == SQLITE_CONSTRAINT_PRIMARYKEY ) ) {
                VerifyDuplicate( db, L"CurrentConditions", feed->currentConditions.id, feed->currentConditions.summary );
            } else if ( rc != SQLITE_DONE ) {
                DebugBreak( );
                throw std::runtime_error { std::format( "Failed to insert CurrentConditions: error {}", rc ) };
            }
        }

        // --- 2. Warnings ---
        if ( !feed->warnings.empty( ) ) {
            sqlite3_stmt* stmtRaw { };
            int rc { sqlite3_prepare16_v2( db.get( ), L"INSERT INTO Warnings (Id, Updated, Title, Published, Summary, Impact, Confidence) VALUES (?, ?, ?, ?, ?, ?, ?);", -1, &stmtRaw, nullptr ) };
            Sqlite3StmtPtr stmt { stmtRaw };
            if ( rc != SQLITE_OK ) throw std::runtime_error { std::format( "Failed to prepare Warnings INSERT: error {}", rc ) };

            for ( auto const& warning : feed->warnings ) {
                sqlite3_reset( stmt.get( ) );

                sqlite3_bind_text16( stmt.get( ), 1, warning.id        .c_str( ), -1, SQLITE_STATIC );
                sqlite3_bind_text16( stmt.get( ), 2, warning.updated   .c_str( ), -1, SQLITE_STATIC );
                sqlite3_bind_text16( stmt.get( ), 3, warning.published .c_str( ), -1, SQLITE_STATIC );
                sqlite3_bind_text16( stmt.get( ), 4, warning.title     .c_str( ), -1, SQLITE_STATIC );
                sqlite3_bind_text16( stmt.get( ), 5, warning.summary   .c_str( ), -1, SQLITE_STATIC );
                sqlite3_bind_text16( stmt.get( ), 6, warning.impact    .c_str( ), -1, SQLITE_STATIC );
                sqlite3_bind_text16( stmt.get( ), 7, warning.confidence.c_str( ), -1, SQLITE_STATIC );

                rc = sqlite3_step( stmt.get( ) );
                if ( ( rc == SQLITE_CONSTRAINT ) || ( rc == SQLITE_CONSTRAINT_PRIMARYKEY ) ) {
                    VerifyDuplicate( db, L"Warnings", warning.id, warning.summary );
                } else if ( rc != SQLITE_DONE ) {
                    DebugBreak( );
                    throw std::runtime_error { std::format( "Failed to insert Warning: error {}", rc ) };
                }
            }
        }

        // --- 3. Forecasts ---
        if ( !feed->forecasts.empty( ) ) {
            sqlite3_stmt* stmtRaw { };
            int rc { sqlite3_prepare16_v2( db.get( ), L"INSERT INTO Forecasts (Id, Title, Updated, Published, Summary, Date, DayOfWeek, IsDaytime) VALUES (?, ?, ?, ?, ?, ?, ?, ?);", -1, &stmtRaw, nullptr ) };
            Sqlite3StmtPtr stmt { stmtRaw };
            if ( rc != SQLITE_OK ) throw std::runtime_error { std::format( "Failed to prepare Forecasts INSERT: error {}", rc ) };

            for ( auto const& forecast : feed->forecasts ) {
                sqlite3_reset( stmt.get( ) );

                sqlite3_bind_text16( stmt.get( ), 1, forecast.id       .c_str( ), -1, SQLITE_STATIC );
                sqlite3_bind_text16( stmt.get( ), 2, forecast.title    .c_str( ), -1, SQLITE_STATIC );
                sqlite3_bind_text16( stmt.get( ), 3, forecast.updated  .c_str( ), -1, SQLITE_STATIC );
                sqlite3_bind_text16( stmt.get( ), 4, forecast.published.c_str( ), -1, SQLITE_STATIC );
                sqlite3_bind_text16( stmt.get( ), 5, forecast.summary  .c_str( ), -1, SQLITE_STATIC );
                sqlite3_bind_text16( stmt.get( ), 6, forecast.date     .c_str( ), -1, SQLITE_STATIC );
                sqlite3_bind_text16( stmt.get( ), 7, forecast.dayOfWeek.c_str( ), -1, SQLITE_STATIC );
                sqlite3_bind_int   ( stmt.get( ), 8, forecast.isDaytime ? 1 : 0 );

                rc = sqlite3_step( stmt.get( ) );
                if ( ( rc == SQLITE_CONSTRAINT ) || ( rc == SQLITE_CONSTRAINT_PRIMARYKEY ) ) {
                    VerifyDuplicate( db, L"Forecasts", forecast.id, forecast.summary );
                } else if ( rc != SQLITE_DONE ) {
                    DebugBreak( );
                    throw std::runtime_error { std::format( "Failed to insert Forecast: error {}", rc ) };
                }
            }
        }

        ExecuteSql( db, L"COMMIT;" );
    } catch ( ... ) {
        ExecuteSql( db, L"ROLLBACK;" );
        throw;
    }
}
