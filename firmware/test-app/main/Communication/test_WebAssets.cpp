#include <doctest/doctest.h>
#include "Communication/IWebAssetProvider.hpp"

using HeatTreatFurnace::Communication::GetMimeType;

TEST_CASE("Web asset types come from the file's extension")
{
    CHECK(GetMimeType("index.html") == "text/html; charset=utf-8");
    CHECK(GetMimeType("app.js") == "application/javascript; charset=utf-8");
    CHECK(GetMimeType("profile.json") == "application/json; charset=utf-8");
    CHECK(GetMimeType("app.js.map") == "application/json");
    CHECK(GetMimeType("fonts/a.woff") == "font/woff");
    CHECK(GetMimeType("fonts/a.woff2") == "font/woff2");
    CHECK(GetMimeType("photo.jpeg") == "image/jpeg");
    CHECK(GetMimeType("page.js/readme") == "application/octet-stream");
    CHECK(GetMimeType("") == "application/octet-stream");
}
