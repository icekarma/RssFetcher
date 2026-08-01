#pragma once

class Warning;
class Forecast;

IXMLDOMNodePtr        GetNode( IXMLDOMNodePtr const& parent, std::wstring const& xpath );

std::wstring          GetNodeText( IXMLDOMNodePtr const& node );
[[maybe_unused]]
std::wstring          GetNodeText( IXMLDOMNodePtr const& parent, std::wstring const& xpath );
[[maybe_unused]]
std::wstring          GetOptionalNodeText( IXMLDOMNodePtr const& parent, std::wstring const& xpath );

std::vector<Warning>  GetWarnings( IXMLDOMNodePtr const& parent );
std::vector<Forecast> GetForecasts( IXMLDOMNodePtr const& parent );

class Warning {

public:

    Warning( ) = default;
    Warning( IXMLDOMNodePtr const& node ):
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

class Forecast {

public:

    Forecast( ) = delete;
    Forecast( IXMLDOMNodePtr const& node ):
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

    std::wstring date;
    std::wstring dayOfWeek;
    bool         isDaytime { };

};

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
