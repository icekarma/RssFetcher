#pragma once

//================================================
// Forward declarations
//================================================

class Warning;
class Forecast;

//================================================
// Function prototypes
//================================================

IXMLDOMNodePtr        GetNode( IXMLDOMNodePtr const& parent, std::wstring const& xpath );

std::wstring          GetNodeText( IXMLDOMNodePtr const& node );
[[maybe_unused]]
std::wstring          GetNodeText( IXMLDOMNodePtr const& parent, std::wstring const& xpath );
[[maybe_unused]]
std::wstring          GetOptionalNodeText( IXMLDOMNodePtr const& parent, std::wstring const& xpath );

std::vector<Warning>  GetWarnings( IXMLDOMNodePtr const& parent );
std::vector<Forecast> GetForecasts( IXMLDOMNodePtr const& parent );

//================================================
// Classes
//================================================

//------------------------------------------------
// Class Warning
//------------------------------------------------

class Warning {

public:

    Warning( ) = default;
    Warning( IXMLDOMNodePtr const& node ):
        id         { GetOptionalNodeText( node, L"atom:id"         ) },
        updated    { GetOptionalNodeText( node, L"atom:updated"    ) },
        title      { GetOptionalNodeText( node, L"atom:title"      ) },
        published  { GetOptionalNodeText( node, L"atom:published"  ) },
        summary    { GetOptionalNodeText( node, L"atom:summary"    ) },
        impact     { GetOptionalNodeText( node, L"atom:impact"     ) },
        confidence { GetOptionalNodeText( node, L"atom:confidence" ) }
    {
        /*empty*/
    }

    std::wstring id;
    std::wstring updated;
    std::wstring title;

    std::wstring published;
    std::wstring summary;

    std::wstring impact;
    std::wstring confidence;

};

//------------------------------------------------
// Class CurrentConditions
//------------------------------------------------

class CurrentConditions {

public:

    CurrentConditions( ) = default;
    CurrentConditions( IXMLDOMNodePtr const& node ):
        id        { GetOptionalNodeText( node, L"atom:id"        ) },
        updated   { GetOptionalNodeText( node, L"atom:updated"   ) },
        published { GetOptionalNodeText( node, L"atom:published" ) },
        summary   { GetOptionalNodeText( node, L"atom:summary"   ) }
    {
        /*empty*/
    }

    std::wstring id;
    std::wstring updated;

    std::wstring published;
    std::wstring summary;
};

//------------------------------------------------
// Class Forecast
//------------------------------------------------

class Forecast {

public:

    Forecast( ) = delete;
    Forecast( IXMLDOMNodePtr const& node ):
        id        { GetOptionalNodeText( node, L"atom:id"        ) },
        updated   { GetOptionalNodeText( node, L"atom:updated"   ) },
        title     { GetOptionalNodeText( node, L"atom:title"     ) },
        published { GetOptionalNodeText( node, L"atom:published" ) },
        summary   { GetOptionalNodeText( node, L"atom:summary"   ) }
    {
        // 1. Parse day of week and daytime/nighttime from title
        size_t colonPos { title.find( L':' ) };
        if ( colonPos != std::wstring::npos ) {
            std::wstring temporal { title.substr( 0, colonPos ) };
            size_t       spacePos { temporal.find( L' ' )       };

            if ( spacePos != std::wstring::npos ) {
                dayOfWeek =   temporal.substr( 0, spacePos );
                isDaytime = ( temporal.find( L" night" ) == std::wstring::npos );
            } else {
                dayOfWeek = temporal;
            }
        }

        // 2. Resolve calendar date using C++20 <chrono>
        if ( !updated.empty( ) && ( updated.size( ) >= 10 ) && !dayOfWeek.empty( ) ) {
            try {
                int y { std::stoi( updated.substr( 0, 4 ) ) };
                int m { std::stoi( updated.substr( 5, 2 ) ) };
                int d { std::stoi( updated.substr( 8, 2 ) ) };

                // Construct the base date from the feed's <updated> timestamp
                std::chrono::year_month_day baseYmd    { std::chrono::year { y }, std::chrono::month { static_cast<unsigned>( m ) }, std::chrono::day { static_cast<unsigned>( d ) } };
                std::chrono::sys_days       baseDays   { baseYmd  };
                std::chrono::weekday        baseWd     { baseDays };
                std::chrono::weekday        targetWd   { DayOfWeekMap.at( dayOfWeek ) };

                // Subtracting std::chrono::weekday objects natively yields a value [0, 6]
                // representing the days until the next occurrence of that weekday (or 0 if today).
                std::chrono::days           diff       { targetWd - baseWd };

                std::chrono::sys_days       targetDays { baseDays + diff };
                std::chrono::year_month_day targetYmd  { targetDays };

                date = std::format( L"{:04d}-{:02d}-{:02d}", static_cast<int>( targetYmd.year( ) ), static_cast<unsigned>( targetYmd.month( ) ), static_cast<unsigned>( targetYmd.day( ) ) );
            }
            catch ( ... ) {
                // Ignore parsing failure; leave date empty
            }
        }
    }

    std::wstring id;
    std::wstring updated;

    std::wstring title;
    std::wstring published;
    std::wstring summary;

    std::wstring date;
    std::wstring dayOfWeek;
    bool         isDaytime { true };

};

//------------------------------------------------
// Class WeatherFeed
//------------------------------------------------

class WeatherFeed {

public:

    WeatherFeed( ) = delete;
    WeatherFeed( IXMLDOMNodePtr const& node ):
        id                { GetOptionalNodeText( node, L"atom:id"      )                                },
        updated           { GetOptionalNodeText( node, L"atom:updated" )                                },
        currentConditions { GetNode( node, L"atom:entry[atom:category[@term=\"Current Conditions\"]]" ) },
        warnings          { GetWarnings( node )                                                         },
        forecasts         { GetForecasts( node )                                                        }
    {
        /*empty*/
    }

    std::wstring id;
    std::wstring updated;

    CurrentConditions     currentConditions;
    std::vector<Warning>  warnings;
    std::vector<Forecast> forecasts;

};
