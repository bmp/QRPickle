#pragma once
// Approximate centres of the 40 CQ (WAZ) zones, for distance estimates when a spot gives only a zone
// (CC Cluster `set/dxcq`, HamAlert's `cq`). Own estimates from the public CQ zone map (owner 2026-12-03);
// a zone spans thousands of km, so a distance from it is shown with "~". Host-safe (test/test_units).

namespace zones {

    struct LatLon {
        float lat, lon;
    };

    // Index = zone - 1.
    constexpr LatLon CQ_CENTRES[40] = {
        {64.0f, -150.0f},  // 1 Alaska, NW Canada
        {65.0f, -80.0f},  // 2 E Canadian Arctic, N Quebec, Labrador
        {45.0f, -118.0f},  // 3 W USA, W Canada
        {42.0f, -95.0f},  // 4 central USA and Canada
        {40.0f, -75.0f},  // 5 E USA, Maritimes
        {23.0f, -102.0f},  // 6 Mexico
        {12.0f, -85.0f},  // 7 Central America
        {20.0f, -70.0f},  // 8 Caribbean
        {6.0f, -66.0f},  // 9 N South America
        {-5.0f, -77.0f},  // 10 W South America
        {-12.0f, -50.0f},  // 11 Brazil
        {-33.0f, -71.0f},  // 12 Chile, W Argentina
        {-33.0f, -60.0f},  // 13 Argentina, Uruguay, Paraguay
        {46.0f, 2.0f},  // 14 W Europe
        {48.0f, 18.0f},  // 15 central Europe
        {55.0f, 40.0f},  // 16 E Europe, European Russia
        {52.0f, 68.0f},  // 17 W Siberia, Central Asia
        {60.0f, 95.0f},  // 18 central Siberia
        {62.0f, 145.0f},  // 19 E Siberia
        {37.0f, 32.0f},  // 20 Turkey, E Mediterranean
        {27.0f, 50.0f},  // 21 Middle East
        {20.0f, 78.0f},  // 22 Indian subcontinent
        {45.0f, 95.0f},  // 23 Mongolia, W China
        {30.0f, 113.0f},  // 24 E China, Taiwan
        {36.0f, 133.0f},  // 25 Japan, Korea
        {15.0f, 102.0f},  // 26 SE Asia mainland
        {12.0f, 135.0f},  // 27 Philippines, W Pacific
        {-2.0f, 115.0f},  // 28 Indonesia, Malaysia
        {-26.0f, 121.0f},  // 29 W Australia
        {-28.0f, 146.0f},  // 30 E Australia
        {12.0f, -165.0f},  // 31 central Pacific, Hawaii
        {-25.0f, 177.0f},  // 32 New Zealand, SW Pacific
        {28.0f, -5.0f},  // 33 NW Africa
        {22.0f, 25.0f},  // 34 NE Africa
        {11.0f, -5.0f},  // 35 W Africa
        {-5.0f, 18.0f},  // 36 central Africa
        {3.0f, 40.0f},  // 37 E Africa
        {-26.0f, 25.0f},  // 38 southern Africa
        {-18.0f, 50.0f},  // 39 Madagascar, Indian Ocean
        {77.0f, 10.0f},  // 40 Arctic: Svalbard, Greenland, Franz Josef Land
    };

    // Centre of CQ zone 1-40; false for anything else.
    inline bool cq_centre(int zone, float& lat, float& lon) {
        if (zone < 1 || zone > 40) return false;
        lat = CQ_CENTRES[zone - 1].lat;
        lon = CQ_CENTRES[zone - 1].lon;
        return true;
    }

}  // namespace zones
