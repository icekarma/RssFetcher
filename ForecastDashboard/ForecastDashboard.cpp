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
// Constants
//================================================

// We select the forecast entries that share the absolute latest Updated timestamp.
// This gives us the full batch of the most recent forecast, ordered chronologically.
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
        "Updated = ( SELECT MAX( Updated ) FROM Forecasts ) "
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
</head>
<body>
    <h2 style="text-align: center;">Surrey Weather Forecast</h2>
    <table>
        <thead>
            <tr>
                <th>Date</th>
                <th>Period</th>
                <th>Forecast</th>
            </tr>
        </thead>
        <tbody>
)" };

std::string HtmlFooter {
    R"(        </tbody>
    </table>
</body>
</html>
)" };

//================================================
// HTML generation
//================================================

std::string GenerateForecastTable( sqlite3* db ) {
    sqlite3_stmt* stmtRaw { };
    if ( sqlite3_prepare_v2( db, SqlForecastQuery, -1, &stmtRaw, nullptr ) != SQLITE_OK ) {
        return std::format( "<p>Database error: {}</p>", sqlite3_errmsg( db ) );
    }
    Sqlite3StmtPtr stmt { stmtRaw };

    std::string html { HtmlHeader };
    bool hasData { };
    int  rc;
    while ( ( rc = sqlite3_step( stmt.get( ) ) ) == SQLITE_ROW ) {
        hasData = true;

        // Fetch strings directly as UTF-8 for HTML injection
        char        const* date        = reinterpret_cast<char const*>( sqlite3_column_text( stmt.get( ), 0 ) );
        char        const* dayOfWeek   = reinterpret_cast<char const*>( sqlite3_column_text( stmt.get( ), 1 ) );
        int         const  isDaytime   =                              ( sqlite3_column_int ( stmt.get( ), 2 ) );
        std::string        summary     = reinterpret_cast<char const*>( sqlite3_column_text( stmt.get( ), 4 ) );
        std::string const  periodClass = isDaytime ? "day" : "night";
        std::string const  periodName  = std::string { dayOfWeek ? dayOfWeek : "Unknown" } + ( isDaytime ? "" : " night" );

        size_t pos { summary.find( " Forecast issued " ) };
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
        html += "            <tr><td colspan=\"3\" style=\"text-align:center;\">No forecast data available.</td></tr>\n";
    }

    html += HtmlFooter;
    return html;
}

//================================================
// Entry Point
//================================================

int main( ) {
    // 1. Initialize the FastCGI library
    FCGX_Init( );

    FCGX_Request request;
    FCGX_InitRequest( &request, 0, 0 );

    // 2. Open the database ONCE. It stays hot in memory.
    // Using UTF-8 native path opening for convenience here, though sqlite3_open16 works fine too.
    sqlite3* dbRaw { };
    int rc { sqlite3_open( "/opt/weather/weather_data.sqlite", &dbRaw ) };
    Sqlite3Ptr db { dbRaw };
    if ( rc != SQLITE_OK ) {
        std::cerr << std::format( "Failed to open SQLite database: error {}\n", rc );
        return 1;
    }

    // 3. Enter the persistent FastCGI accept loop
    // The web server manages this process; it will block here until a request arrives.
    while ( FCGX_Accept_r( &request ) >= 0 ) {
        // Generate the HTML payload
        std::string htmlPayload { GenerateForecastTable( db.get( ) ) };

        // HTTP headers MUST be separated from the body by a double CRLF (\r\n\r\n)
        std::string httpResponse = std::format(
            "Content-type: text/html; charset=utf-8\r\n"
            "Content-Length: {}\r\n"
            "\r\n"
            "{}",
            htmlPayload.size( ),
            htmlPayload
        );

        // Write the full payload back to the FastCGI output stream
        FCGX_PutStr( httpResponse.data( ), static_cast<int>( httpResponse.size( ) ), request.out );

        // FCGX_Accept_r automatically flushes and closes the stream on the next loop iteration.
    }

    return 0;
}
