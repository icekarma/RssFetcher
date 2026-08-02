#pragma once

#include "Weather.h"
#include "Deleters.h"

Sqlite3Ptr InitializeDatabase( std::wstring const& dbPath );
void       SaveWeatherFeedToDatabase( Sqlite3Ptr const& db, WeatherFeed const* feed );
