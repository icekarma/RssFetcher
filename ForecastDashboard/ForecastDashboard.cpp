#include "pch.h"

//================================================
// RAII database deleters
//================================================

class Sqlite3Deleter {

public:

    void operator()( sqlite3* db ) const {
        if ( db ) {
            sqlite3_close_v2( db );
        }
    }

};
using Sqlite3Ptr = std::unique_ptr<sqlite3, Sqlite3Deleter>;

class Sqlite3StmtDeleter {

public:

    void operator()( sqlite3_stmt* stmt ) const {
        if ( stmt ) {
            sqlite3_finalize( stmt );
        }
    }

};
using Sqlite3StmtPtr = std::unique_ptr<sqlite3_stmt, Sqlite3StmtDeleter>;

//================================================
// Signal handling
//================================================

volatile sig_atomic_t g_ReloadDatabase { };

void SigUsr1Handler( int /*signum*/ ) {
    g_ReloadDatabase = 1;
}

//================================================
// Constants
//================================================

char const* SqlTimestampsQuery {
    "SELECT DISTINCT "
        "Updated "
    "FROM "
        "Forecasts "
    "ORDER BY "
        "Updated DESC"
    ";"
};

char const* SqlForecastQuery {
    "SELECT "
        "Date, "
        "DayOfWeek, "
        "IsDaytime, "
        "Title, "
        "Summary "
    "FROM "
        "Forecasts "
    "WHERE "
        "Updated = ? "
    "ORDER BY "
        "Date ASC, "
        "IsDaytime DESC"
    ";"
};

std::string HtmlHeader {
    R"(<!DOCTYPE html>
<html lang="en">
<head>
    <meta charset="UTF-8">
    <title>Surrey Weather Forecast</title>
    <link rel="icon" type="image/png" href="/weather_/weather-016.png" sizes="16x16">
    <link rel="icon" type="image/png" href="/weather_/weather-024.png" sizes="24x24">
    <link rel="icon" type="image/png" href="/weather_/weather-032.png" sizes="32x32">
    <link rel="icon" type="image/png" href="/weather_/weather-048.png" sizes="48x48">
    <link rel="icon" type="image/png" href="/weather_/weather-064.png" sizes="64x64">
    <link rel="icon" type="image/png" href="/weather_/weather-128.png" sizes="128x128">
    <link rel="icon" type="image/png" href="/weather_/weather-180.png" sizes="180x180">
    <link rel="icon" type="image/png" href="/weather_/weather-192.png" sizes="192x192">
    <link rel="icon" type="image/png" href="/weather_/weather-256.png" sizes="256x256">
    <link rel="icon" type="image/png" href="/weather_/weather-512.png" sizes="512x512">
    <link rel="stylesheet" type="text/css" href="/weather_/ForecastDashboard.css">
    <script>
        document.addEventListener( 'DOMContentLoaded', ( ) => {
            document.querySelectorAll( '.local-time' ).forEach( el => {
                const date = new Date( el.textContent || el.value );
                if ( !isNaN( date ) ) {
                    el.textContent = date.toLocaleString( );
                }
            } );
        } );
    </script>
</head>
<body>
    <h2 style="text-align: center;">Surrey Weather Forecast</h2>
)" };

std::string HtmlFooter {
    R"(        </tbody>
    </table>
</body>
</html>
)" };

char const* DatabasePath { "/opt/weather/weather_data.sqlite" };

//================================================
// Helper functions
//================================================

std::string DecodeQueryString( std::string const& query ) {
    size_t const length { query.size( ) };
    std::string result;
    result.reserve( length );
    for ( size_t i { }; i < length; ++i ) {
        if ( ( query[i] == '%' ) && ( ( i + 2 ) < length ) ) {
            int hexVal;
            if ( sscanf( query.c_str( ) + i + 1, "%2x", &hexVal ) == 1 ) {
                result += static_cast<char>( hexVal );
                i += 2;
            }
        } else if ( query[i] == '+' ) {
            result += ' ';
        } else {
            result += query[i];
        }
    }
    return result;
}

//================================================
// HTML generation
//================================================

std::string GenerateForecastTable( Sqlite3Ptr const& db, std::string const& queryString ) {
    std::string html { HtmlHeader };

    // Safety check in case the database failed to open during a reload
    if ( !db ) {
        return html + "<p>Database connection unavailable.</p></body></html>";
    }

    // 1. Parse the selected timestamp from the query string (e.g., "updated=2026-08-09T18:00:00Z")
    std::string       selectedTimestamp;
    std::string const decodedQuery      { DecodeQueryString( queryString ) };
    size_t      const pos               { decodedQuery.find( "updated="  ) };
    if ( pos != std::string::npos ) {
        selectedTimestamp = decodedQuery.substr( pos + 8 ); // 8 is length of "updated="
        size_t const ampPos { selectedTimestamp.find( '&' ) };
        if ( ampPos != std::string::npos ) {
            selectedTimestamp = selectedTimestamp.substr( 0, ampPos );
        }
    }

    // 2. Query all available timestamps for the dropdown
    sqlite3_stmt* stmtTimestampsRaw { };
    if ( sqlite3_prepare_v2( db.get( ), SqlTimestampsQuery, -1, &stmtTimestampsRaw, nullptr ) != SQLITE_OK ) {
        return html + std::format( "<p>Database error (timestamps): {}</p></body></html>", sqlite3_errmsg( db.get( ) ) );
    }
    Sqlite3StmtPtr stmtTimestamps { stmtTimestampsRaw };

    html += "    <form method=\"GET\" action=\"/weather\" style=\"text-align: center; margin-bottom: 2rem;\">\n"
            "        <label for=\"updated\"><strong>Select Forecast Version:</strong> </label>\n"
            "        <select name=\"updated\" id=\"updated\" onchange=\"this.form.submit()\">\n";

    std::string latestTimestamp;
    bool isFirst { true };
    while ( sqlite3_step( stmtTimestamps.get( ) ) == SQLITE_ROW ) {
        char const* ts { reinterpret_cast<char const*>( sqlite3_column_text( stmtTimestamps.get( ), 0 ) ) };
        if ( !ts ) {
            continue;
        }

        std::string const timestampStr { ts };
        if ( isFirst ) {
            latestTimestamp = timestampStr;
            isFirst = false;
        }

        bool const isSelected { ( selectedTimestamp == timestampStr ) || ( selectedTimestamp.empty( ) && ( timestampStr == latestTimestamp ) ) };

        html += std::format(
            "            <option value=\"{}\" class=\"local-time\"{}>{}</option>\n",
            timestampStr,
            isSelected ? " selected" : "",
            timestampStr // The JS script will overwrite this text with local time
        );
    }

    html += "        </select>\n"
            "    </form>\n"
            "    <table>\n"
            "        <thead>\n"
            "            <tr>\n"
            "                <th>Date</th>\n"
            "                <th>Period</th>\n"
            "                <th>Forecast</th>\n"
            "            </tr>\n"
            "        </thead>\n"
            "        <tbody>\n";

    // If nothing was selected, default to the latest timestamp found
    if ( selectedTimestamp.empty( ) ) {
        selectedTimestamp = latestTimestamp;
    }

    // 3. Query the actual forecast data using parameterized binding
    sqlite3_stmt* stmtForecastRaw { };
    if ( sqlite3_prepare_v2( db.get( ), SqlForecastQuery, -1, &stmtForecastRaw, nullptr ) != SQLITE_OK ) {
        return html + std::format( "<tr><td colspan=\"3\">Database error (forecast): {}</td></tr></tbody></table></body></html>", sqlite3_errmsg( db.get( ) ) );
    }
    Sqlite3StmtPtr stmtForecast { stmtForecastRaw };

    // Safely bind the selected timestamp
    sqlite3_bind_text( stmtForecast.get( ), 1, selectedTimestamp.c_str( ), -1, SQLITE_TRANSIENT );

    bool hasData { };
    while ( sqlite3_step( stmtForecast.get( ) ) == SQLITE_ROW ) {
        hasData = true;

        char        const* date        { reinterpret_cast<char const*>( sqlite3_column_text( stmtForecast.get( ), 0 ) ) };
        char        const* dayOfWeek   { reinterpret_cast<char const*>( sqlite3_column_text( stmtForecast.get( ), 1 ) ) };
        int         const  isDaytime   {                              ( sqlite3_column_int ( stmtForecast.get( ), 2 ) ) };
        char        const* summaryRaw  { reinterpret_cast<char const*>( sqlite3_column_text( stmtForecast.get( ), 4 ) ) };

        std::string        summary     { summaryRaw ? summaryRaw : ""        };
        std::string const  periodClass { isDaytime  ? "day"      : "night"   };
        std::string const  periodName  { std::string { dayOfWeek ? dayOfWeek : "Unknown" } + ( isDaytime ? "" : " night" ) };
        size_t      const  pos         { summary.find( " Forecast issued " ) };
        if ( pos != std::string::npos ) {
            summary = summary.substr( 0, pos );
        }

        html += std::format(
            "            <tr>\n"
            "                <td>{}</td>\n"
            "                <td class=\"{}\">{}</td>\n"
            "                <td>{}</td>\n"
            "            </tr>\n",
            date ? date : "",
            periodClass, periodName,
            summary
        );
    }

    if ( !hasData ) {
        html += "            <tr><td colspan=\"3\" style=\"text-align:center;\">No forecast data available for this time.</td></tr>\n";
    }

    html += HtmlFooter;
    return html;
}

//================================================
// Entry Point
//================================================

int main( ) {
    struct sigaction sa { };
    sigemptyset( &sa.sa_mask );
    sa.sa_handler = SigUsr1Handler;
    sa.sa_flags   = SA_RESTART;
    errno = 0;
    if ( sigaction( SIGUSR1, &sa, nullptr ) == -1 ) {
        auto err { errno };
        std::cerr << std::format( "Failed to register SIGUSR1 handler: error {} [{}]\n", strerror( err ), err );
        return 1;
    }

    FCGX_Request request;
    FCGX_Init( );
    FCGX_InitRequest( &request, 0, 0 );

    sqlite3* dbRaw { };
    if ( sqlite3_open( DatabasePath, &dbRaw ) != SQLITE_OK ) {
        std::cerr << std::format( "Failed to open SQLite database: error {}\n", sqlite3_errmsg( dbRaw ) );
        return 1;
    }
    Sqlite3Ptr db { dbRaw };

    while ( FCGX_Accept_r( &request ) >= 0 ) {
        if ( g_ReloadDatabase ) {
            g_ReloadDatabase = 0;

            db.reset( );
            if ( sqlite3_open( DatabasePath, &dbRaw ) != SQLITE_OK ) {
                std::cerr << std::format( "Failed to reopen SQLite database during reload: error {}\n", sqlite3_errmsg( dbRaw ) );
            } else {
                db.reset( dbRaw );
            }
        }

        char        const* queryEnv     { FCGX_GetParam( "QUERY_STRING", request.envp ) };
        std::string const  queryString  { queryEnv ? queryEnv : "" };
        std::string const  htmlPayload  { GenerateForecastTable( db, queryString ) };
        std::string const  httpResponse { std::format(
            "Content-type: text/html; charset=utf-8\r\n"
            "Content-Length: {}\r\n"
            "\r\n"
            "{}",
            htmlPayload.size( ),
            htmlPayload
        ) };

        FCGX_PutStr( httpResponse.data( ), static_cast<int>( httpResponse.size( ) ), request.out );
    }

    return 0;
}
