#include "icons.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>

namespace lqol {
namespace {

// Verified GTA VI (build 1.0.2.1) map blip icons:
//   - ID 0: Style's own default icon (no SET_BLIP_SPRITE override)
//   - IDs 1..94: Original catalog IDs preserved for marker/config compatibility
//   - IDs 95..262: Curated 64x64 icons verified in BOTH blip_data.#mt (map_sprite_table) and blips.#td
const IconCatalogEntry kIconCatalog[] = {
    // Style default
    {0, "Default", "Destination / Waypoint (Default)", "(style default)", 0x00000000u},

    // General & Pins
    {1, "General & Pins", "Wanted Star", "blip_wanted_star", 0x17CE5DE0u},
    {2, "General & Pins", "Secret", "blip_secret", 0x541FD688u},
    {3, "General & Pins", "Objective", "blip_objective", 0xDDFBA6ABu},
    {4, "General & Pins", "Target", "blip_npc_target", 0xBC57CCC5u},
    {5, "General & Pins", "Skull", "blip_emoji_skull", 0x75AA4B2Eu},
    {6, "General & Pins", "Dead / X", "blip_player_dead", 0x5306BA0Eu},
    {7, "General & Pins", "Lock", "blip_lock", 0x13184D2Bu},
    {8, "General & Pins", "Cash", "blip_cash", 0x84B5D2CCu},
    {9, "General & Pins", "Unknown Mission (?)", "blip_mission_unknown", 0x84BA40CCu},
    {10, "General & Pins", "Stranger / Speech", "blip_speech_bubble", 0xD8168EA8u},

    // Home & Safehouse
    {11, "Home & Safehouse", "House / Safehouse", "blip_house", 0x9386A142u},
    {12, "Home & Safehouse", "Garage", "blip_garage", 0x79B23F08u},
    {13, "Home & Safehouse", "Bed", "blip_ambient_bed", 0xB70DBA22u},
    {14, "Home & Safehouse", "Wardrobe", "blip_ambient_wardrobe", 0x0985827Fu},
    {15, "Home & Safehouse", "Fridge", "blip_ambient_fridge", 0x0688B84Fu},
    {16, "Home & Safehouse", "Bath", "blip_ambient_bath", 0x06A194F4u},

    // Shops & Services
    {17, "Shops & Services", "Bank", "blip_location_bank", 0x8A7166BCu},
    {18, "Shops & Services", "ATM", "blip_ambient_atm", 0xB3A91E6Du},
    {19, "Shops & Services", "Gun Store", "blip_store_gun", 0x66DB6F9Du},
    {20, "Shops & Services", "Gun Range", "blip_store_gun_range", 0x018AF01Du},
    {21, "Shops & Services", "Clothes Store", "blip_store_clothes", 0x3B82B0C7u},
    {22, "Shops & Services", "Shoe Store", "blip_store_shoe", 0x65FAEDADu},
    {23, "Shops & Services", "Barber", "blip_store_barber", 0x93B89D7Cu},
    {24, "Shops & Services", "Tattoo", "blip_store_tattoo", 0xB634C66Cu},
    {25, "Shops & Services", "Jewelry Store", "blip_store_jewelry", 0x9AF6BE37u},
    {26, "Shops & Services", "Pawn Shop", "blip_store_pawn", 0x6A1DF6ABu},
    {27, "Shops & Services", "Electronics Store", "blip_store_electronics", 0x51B0943Eu},
    {28, "Shops & Services", "Convenience Store", "blip_store_convenience", 0x48B01986u},
    {29, "Shops & Services", "Liquor Store", "blip_store_liquor", 0xD78F60F5u},
    {30, "Shops & Services", "Gas Station", "blip_store_gas_station", 0x6A226E4Eu},
    {31, "Shops & Services", "Bar", "blip_store_bar", 0x7602FCD1u},
    {32, "Shops & Services", "Nightclub", "blip_location_nightclub", 0xB33783B6u},
    {33, "Shops & Services", "Food / Restaurant", "blip_store_food", 0x881D1193u},
    {34, "Shops & Services", "Ice Cream", "blip_store_ice_cream", 0xD64E1F39u},
    {35, "Shops & Services", "Car Rental", "blip_location_car_rental", 0x9FB3E473u},
    {36, "Shops & Services", "Bus Stop", "blip_ambient_bus_stop", 0x99514BBEu},
    {37, "Shops & Services", "Train Station", "blip_location_train_station", 0xC55BD936u},

    // Vehicles & Transport
    {38, "Vehicles & Transport", "Car", "blip_car", 0x682549AAu},
    {39, "Vehicles & Transport", "Motorcycle", "blip_motorcycle", 0xAC87DCA2u},
    {40, "Vehicles & Transport", "Van", "blip_van", 0xE3C9FC15u},
    {41, "Vehicles & Transport", "Taxi", "blip_taxi", 0xB937A2EFu},
    {42, "Vehicles & Transport", "Boat", "blip_boat", 0x525CC367u},
    {43, "Vehicles & Transport", "Plane", "blip_plane", 0x41A03275u},
    {44, "Vehicles & Transport", "Large X (Destroyed Veh)", "blip_vehicle_destroyed", 0x18A11429u},

    // Activities, Gangs & Combat
    {45, "Activities, Gangs & Combat", "Golf", "blip_activity_golf", 0x2466D4D8u},
    {46, "Activities, Gangs & Combat", "Stunt Jump", "blip_ambient_stunt_jumps", 0xE0269791u},
    {47, "Activities, Gangs & Combat", "Pistol", "blip_weapon_pistol", 0xEF7FA428u},
    {48, "Activities, Gangs & Combat", "Person (NPC)", "blip_npc", 0xD13F4C9Cu},
    {49, "Activities, Gangs & Combat", "Person (Large)", "blip_npc_large", 0x5F2E9CF3u},
    {50, "Activities, Gangs & Combat", "Gang Hideout", "blip_location_gang_hideout", 0x944E8C34u},
    {51, "Activities, Gangs & Combat", "Gang: Kingfishers", "blip_gang_kingfishers", 0x647E18D2u},
    {52, "Activities, Gangs & Combat", "Gang: Kolts", "blip_gang_kolts", 0xE6AEA634u},
    {53, "Activities, Gangs & Combat", "Gang: M7", "blip_gang_m7", 0x35FE788Au},
    {54, "Activities, Gangs & Combat", "Mission: Hunter", "blip_mission_hunter", 0x338A29B8u},
    {55, "Activities, Gangs & Combat", "Mission: Kyle", "blip_mission_kyle", 0xEAF3DB8Eu},
    {56, "Activities, Gangs & Combat", "Mission: Moses", "blip_mission_moses", 0x1BB6695Du},

    // Extra Verified Live 1.0.2.1 Icons (real internal names verified directly from GTA VI blips.ztd)
    {57, "Activities, Gangs & Combat", "Dirt Racing", "blip_activity_dirt_racing", 0x05EAE21Eu},
    {58, "Activities, Gangs & Combat", "Mudclub: Billy", "blip_activity_mudclub_billy", 0x306259FBu},
    {59, "Activities, Gangs & Combat", "Drone Racing", "blip_activity_racing_drone", 0x56798970u},
    {60, "Activities, Gangs & Combat", "Mudclub Challenge", "blip_activity_mudclub_challenge", 0x65AC0C8Eu},
    {61, "Activities, Gangs & Combat", "Track Racing", "blip_activity_racing_track", 0x6CC96B2Bu},
    {62, "Activities, Gangs & Combat", "Racing Challenge", "blip_activity_racing_challenge", 0x7FEC961Bu},
    {63, "Activities, Gangs & Combat", "Mudclub Score", "blip_activity_mudclub_score", 0x9BC02FAAu},
    {64, "Activities, Gangs & Combat", "Offroad Racing", "blip_activity_racing_offroad", 0x9F8843E2u},
    {65, "Activities, Gangs & Combat", "Mudclub Swamp Run", "blip_activity_mudclub_swamprun", 0xAE979184u},
    {66, "Activities, Gangs & Combat", "Mudclub", "blip_activity_mudclub", 0xD244B25Du},
    {67, "Activities, Gangs & Combat", "Mudclub Hill Climb", "blip_activity_mudclub_hillclimb", 0xEA1316FDu},
    {68, "Shops & Services", "Thrift Clothes Store", "blip_store_clothes_thrift", 0x31E11456u},
    {69, "Shops & Services", "Pay 'n' Spray", "blip_store_paynspray", 0x40523E2Eu},
    {70, "Shops & Services", "Takeaway Food", "blip_store_food_takeaway", 0x849B1D6Fu},
    {71, "Shops & Services", "Car Mod Shop (Standard)", "blip_store_mod_car_standard", 0x97BD3C29u},
    {72, "Shops & Services", "Souvenir Clothes", "blip_store_clothes_souvenir", 0xB6F0D362u},
    {73, "Shops & Services", "Sports Clothes", "blip_store_clothes_sports", 0xF33EC03Au},
    {74, "Shops & Services", "Ambient: Souvenir Clothes", "blip_ambient_store_clothes_souvenir", 0x40694D7Fu},
    {75, "Shops & Services", "Ambient: Food Store", "blip_ambient_store_food", 0x8BFD1C07u},
    {76, "Shops & Services", "EV Charge Station", "blip_ambient_charge_station", 0x9E25E68Du},
    {77, "Shops & Services", "Bar / Tankard", "blip_ambient_bar_tankard", 0xA0363997u},
    {78, "Shops & Services", "Store Kiosk", "blip_ambient_store_kiosk", 0xFBE40359u},
    {79, "Activities, Gangs & Combat", "Gang: La Polilla Negra", "blip_gang_pollilanegra", 0xD313BF42u},
    {80, "Activities, Gangs & Combat", "Mission: Cash Pocket", "blip_mission_cash_pocket", 0x5AFD2337u},
    {81, "Activities, Gangs & Combat", "Meditation (Activity)", "blip_activity_meditation", 0xE0A3A8AAu},
    {82, "Shops & Services", "Car Mod Shop (Offroad)", "blip_store_mod_car_offroad", 0x0F7779E7u},
    {83, "Shops & Services", "Nightclub: N1N", "blip_location_nightclub_n1n", 0x202EDEDFu},
    {84, "General & Pins", "Tip: Car", "blip_tips_car", 0x3F11EF08u},
    {85, "General & Pins", "Tip: Drugs", "blip_tips_drugs", 0x46D5D7ECu},
    {86, "Shops & Services", "Car Mod Shop (Race)", "blip_store_mod_car_race", 0x483BBFABu},
    {87, "Shops & Services", "Bike Mod Shop (Offroad)", "blip_store_mod_bike_offroad", 0x4FDC4A20u},
    {88, "Activities, Gangs & Combat", "Fishing", "blip_ambient_activity_fishing", 0x59DE5C6Cu},
    {89, "Shops & Services", "Bar: Rusty Anchor", "blip_location_bar_rusty_anchor", 0x5EB74940u},
    {90, "Shops & Services", "Car Mod Shop (Vintage)", "blip_store_mod_car_vintage", 0x81D65F88u},
    {91, "Activities, Gangs & Combat", "Mission: Meditation", "blip_mission_meditation", 0xA298613Fu},
    {92, "Shops & Services", "Strip Club: Delights", "blip_location_strip_club_delights", 0xE23EAEDCu},
    {93, "General & Pins", "Underwater Collectible", "blip_ambient_collectible_underwater", 0xF0FEEE5Cu},
    {94, "General & Pins", "AI Assistant", "blip_ambient_ai_assistant", 0xF375E1F2u},

    // Extended Verified 1.0.2.1 Icons (verified in both blip_data.#mt map_sprite_table and blips.#td)
    {95, "Markers & Shapes", "Marker: Star", "blip_marker_star", 0x67FA19ACu},
    {96, "Markers & Shapes", "Marker: Heart", "blip_marker_heart", 0x26CF46FCu},
    {97, "Markers & Shapes", "Marker: Diamond", "blip_marker_diamond", 0x581C9BC5u},
    {98, "Markers & Shapes", "Marker: Circle", "blip_marker_circle", 0x607AB926u},
    {99, "Markers & Shapes", "Marker: Square", "blip_marker_square", 0xE1D45AF8u},
    {100, "Markers & Shapes", "Marker: Triangle", "blip_marker_triangle", 0xDF8BF404u},
    {101, "General & Pins", "Attention (!)", "blip_attention", 0xD1D3320Fu},
    {102, "General & Pins", "Warning Triangle", "blip_warning_triangle", 0x8B2C8EAFu},
    {103, "General & Pins", "Clock", "blip_clock", 0xFCB21626u},
    {104, "General & Pins", "Trophy", "blip_trophy", 0xAD2B7E4Eu},
    {105, "General & Pins", "Favorite", "blip_favorite_item", 0xAA115643u},
    {106, "General & Pins", "New Star", "blip_new_item_star", 0xF2E28263u},
    {107, "General & Pins", "Discoverables", "blip_discoverables", 0x21E94165u},
    {108, "General & Pins", "Map", "blip_map", 0x21EB8BDFu},
    {109, "General & Pins", "Vantage Point", "blip_vantage_point", 0x9620A21Du},
    {110, "General & Pins", "Investigation", "blip_investigation", 0xD0346E16u},
    {111, "General & Pins", "Law / Police Badge", "blip_law", 0x11229E72u},
    {112, "General & Pins", "Door / Entrance", "blip_door", 0xC9BCB24Au},
    {113, "General & Pins", "Parking", "blip_parking", 0x13648A46u},
    {114, "General & Pins", "Cell Tower", "blip_cell_tower", 0x416F352Cu},
    {115, "General & Pins", "Checkmark / Complete", "blip_complete", 0x38329EA4u},
    {116, "General & Pins", "Briefcase", "blip_briefcase", 0xEDAF5433u},
    {117, "General & Pins", "Task Tracker", "blip_task_tracker", 0x7AAA54DAu},
    {118, "General & Pins", "Tracker", "blip_tracker", 0xC053BFE9u},
    {119, "General & Pins", "Waypoint Pin", "blip_waypoint", 0x9D9CBBA2u},
    {120, "Home & Safehouse", "Penthouse", "blip_penthouse", 0x99518E33u},
    {121, "Home & Safehouse", "Cabana", "blip_cabana", 0xED59C0E8u},
    {122, "Home & Safehouse", "Garage (Owned)", "blip_garage_purchased", 0x9FB6C800u},
    {123, "Home & Safehouse", "Storage", "blip_location_storage", 0x5AA4336Bu},
    {124, "Home & Safehouse", "Big House Storage", "blip_location_big_house_storage", 0xD6D67A87u},
    {125, "Home & Safehouse", "Weapon Locker", "blip_location_weapon_locker", 0xAAD66496u},
    {126, "Home & Safehouse", "Planning Room", "blip_room_planning", 0x393423FEu},
    {127, "Home & Safehouse", "Hotel", "blip_location_hotel", 0xC9A8F541u},
    {128, "Home & Safehouse", "Resort", "blip_location_resort", 0x29DE0E63u},
    {129, "Home & Safehouse", "Trailer", "blip_location_donnie_trailer", 0x2ACF9578u},
    {130, "Shops & Services", "Mall", "blip_store_mall", 0xFA67A812u},
    {131, "Shops & Services", "Car Showroom", "blip_store_car_showroom", 0x6B62258Au},
    {132, "Shops & Services", "Car Wash", "blip_store_car_wash", 0xC3FC38E7u},
    {133, "Shops & Services", "Custom Autos", "blip_store_custom_autos", 0x1ED31C24u},
    {134, "Shops & Services", "Paint Shop", "blip_store_paint", 0x850DC90Eu},
    {135, "Shops & Services", "Scrapyard", "blip_store_scrapyard", 0x5C5E6D89u},
    {136, "Shops & Services", "Formal Clothes", "blip_store_clothes_formal", 0x8FA3C7FFu},
    {137, "Shops & Services", "Deli", "blip_store_deli", 0xAA6D38FDu},
    {138, "Shops & Services", "Flea Market", "blip_store_flea", 0x74EA0FCDu},
    {139, "Shops & Services", "Flower Shop", "blip_store_flower", 0xA171E888u},
    {140, "Shops & Services", "Loan Shop", "blip_store_loans", 0x7AA85312u},
    {141, "Shops & Services", "Snack Store", "blip_store_snack", 0xFA9EEDC0u},
    {142, "Shops & Services", "Souvenir Shop", "blip_store_souvenir", 0x12AEEFFDu},
    {143, "Shops & Services", "Pawn & Gun Shop", "blip_store_pawn_gun", 0x8EF77BCEu},
    {144, "Shops & Services", "High-Value Jewelry", "blip_store_jewelry_high_value", 0xB3BC59B5u},
    {145, "Shops & Services", "Burger Shot", "blip_store_food_burgershot", 0x90C51895u},
    {146, "Shops & Services", "Pollo Diablo", "blip_store_food_pollodiablo", 0x635F4717u},
    {147, "Shops & Services", "Taco Bomb", "blip_store_food_tacobomb", 0xD1B292E6u},
    {148, "Shops & Services", "Bike Mod Shop", "blip_store_mod_bike", 0xBE46E1F6u},
    {149, "Shops & Services", "Boat Mod Shop", "blip_store_mod_boat", 0xB3C891A9u},
    {150, "Shops & Services", "Car Mod: High-End", "blip_store_mod_car_highend", 0x19352B37u},
    {151, "Shops & Services", "Car Mod: Lowrider", "blip_store_mod_car_lowrider", 0xC5CA9293u},
    {152, "Shops & Services", "Car Mod: Muscle", "blip_store_mod_car_muscle", 0x7AC08618u},
    {153, "Shops & Services", "Car Mod: Street", "blip_store_mod_car_street", 0xBE6BE285u},
    {154, "Shops & Services", "Car Mod: Donk", "blip_store_mod_car_donk", 0x38BDCA70u},
    {155, "Shops & Services", "Car Mod: Hotrod", "blip_store_mod_car_hotrod", 0xEC0FFCD0u},
    {156, "Locations & Landmarks", "Police Station", "blip_location_police_station", 0xECDA47B5u},
    {157, "Locations & Landmarks", "Prison", "blip_location_prison", 0x85A5193Du},
    {158, "Locations & Landmarks", "Helipad", "blip_location_helipad", 0x6521E3D0u},
    {159, "Locations & Landmarks", "Hangar", "blip_location_hanger", 0x84D621E7u},
    {160, "Locations & Landmarks", "Dock / Marina", "blip_location_dock", 0x7D52716Du},
    {161, "Locations & Landmarks", "Monument", "blip_location_monument", 0x13FA58B2u},
    {162, "Locations & Landmarks", "Enterprise", "blip_location_enterprise", 0x0DAA10C8u},
    {163, "Locations & Landmarks", "High-Value Bank", "blip_location_bank_high_value", 0x567B1C9Fu},
    {164, "Locations & Landmarks", "Strip Club", "blip_location_strip_club", 0x4E19BC13u},
    {165, "Locations & Landmarks", "Malibu Club", "blip_location_malibu_club_01", 0x6224F356u},
    {166, "Locations & Landmarks", "Nightclub: The Vault", "blip_location_nightclub_thevault", 0x3E16338Au},
    {167, "Locations & Landmarks", "Nightclub: VYB", "blip_location_nightclub_vyb", 0xDC99E300u},
    {168, "Locations & Landmarks", "Nightclub: DII", "blip_location_nightclub_dii", 0xF9BE4C27u},
    {169, "Locations & Landmarks", "Nightclub: Jack of Hearts", "blip_location_nightclub_jackhearts", 0xE8780CB6u},
    {170, "Locations & Landmarks", "Gym: Ajax", "blip_location_gym_ajax", 0x469F4711u},
    {171, "Locations & Landmarks", "Drugs Location", "blip_location_drugs", 0x746143C9u},
    {172, "Locations & Landmarks", "Synthetic Lab", "blip_location_synthetic_lab", 0x4AF57DF0u},
    {173, "Locations & Landmarks", "Lock-Up", "blip_location_lock_up", 0x55CACA67u},
    {174, "Locations & Landmarks", "Kenton's Boat", "blip_location_kentons_boat", 0xCCF77573u},
    {175, "Vehicles & Transport", "Helicopter", "blip_heli", 0xF41EFBB0u},
    {176, "Vehicles & Transport", "Bicycle", "blip_bicycle", 0x64B67C65u},
    {177, "Vehicles & Transport", "Sports Car", "blip_car_sports", 0xA23926B0u},
    {178, "Vehicles & Transport", "Premium Taxi", "blip_taxi_premium", 0x14B16077u},
    {179, "Vehicles & Transport", "Boat Hire", "blip_boat_hire", 0x1F69E143u},
    {180, "Vehicles & Transport", "Vehicle Fuel", "blip_vehicle_fuel", 0x87EF4F69u},
    {181, "Vehicles & Transport", "Vehicle Repair", "blip_vehicle_repair", 0xC01281E5u},
    {182, "Vehicles & Transport", "Vehicle Key", "blip_vehicle_key", 0x4E30FBC1u},
    {183, "Vehicles & Transport", "Vehicle Cargo", "blip_vehicle_cargo", 0xC7B47821u},
    {184, "Vehicles & Transport", "Stolen Vehicle", "blip_vehicle_stolen", 0x3EC30278u},
    {185, "Vehicles & Transport", "Vehicle Boost", "blip_vehicle_boost", 0x83A1C829u},
    {186, "Vehicles & Transport", "Vehicle Battery", "blip_vehicle_battery", 0x010BDA73u},
    {187, "Vehicles & Transport", "Impounded Vehicle", "blip_impounded", 0xAB2D68FBu},
    {188, "Activities, Gangs & Combat", "Base Jump", "blip_activity_base_jump", 0xF67E56C2u},
    {189, "Activities, Gangs & Combat", "Basketball", "blip_activity_basketball", 0xF9E55B2Cu},
    {190, "Activities, Gangs & Combat", "American Football", "blip_activity_american_football", 0x473DC3DEu},
    {191, "Activities, Gangs & Combat", "Gym", "blip_activity_gym", 0x7AE756E4u},
    {192, "Activities, Gangs & Combat", "Hunting", "blip_activity_hunting", 0x37DF1535u},
    {193, "Activities, Gangs & Combat", "Kayak", "blip_activity_kayak", 0x79207256u},
    {194, "Activities, Gangs & Combat", "Mountain Bike", "blip_activity_mountain_bike", 0xCB74A242u},
    {195, "Activities, Gangs & Combat", "Pool / Billiards", "blip_activity_pool", 0xFE35452Au},
    {196, "Activities, Gangs & Combat", "Racing", "blip_activity_racing", 0xF2324A95u},
    {197, "Activities, Gangs & Combat", "Bike Racing", "blip_activity_racing_bike", 0xBC05CAEBu},
    {198, "Activities, Gangs & Combat", "Street Racing", "blip_activity_racing_street", 0xB74E5B88u},
    {199, "Activities, Gangs & Combat", "Demolition Derby", "blip_activity_racing_demolition", 0xA5BA7755u},
    {200, "Activities, Gangs & Combat", "Shooting Range", "blip_activity_shooting_range", 0x051E9235u},
    {201, "Activities, Gangs & Combat", "Airboat Tour", "blip_activity_airboat_tour", 0x757E9B30u},
    {202, "Activities, Gangs & Combat", "Boat Tour", "blip_activity_boat_tour", 0x17401BC8u},
    {203, "Activities, Gangs & Combat", "Swimming Pool", "blip_activity_swimming_pool", 0xE0D4FE46u},
    {204, "Activities, Gangs & Combat", "Knife Flight", "blip_activity_knife_flight", 0x70327748u},
    {205, "Activities, Gangs & Combat", "Under the Bridge", "blip_activity_bridge_flight", 0xBBF8D14Du},
    {206, "Activities, Gangs & Combat", "Medal", "blip_activity_medal", 0x91E8BD35u},
    {207, "Gangs, Heists & Crime", "Gang: San4San", "blip_gang_san4san", 0x2E52CD0Fu},
    {208, "Gangs, Heists & Crime", "Gang: Guardia Brothers", "blip_gang_guardiabrothers", 0xF31B2A2Au},
    {209, "Gangs, Heists & Crime", "Gang: Final Chapter", "blip_gang_final_chapter", 0x41E65AA9u},
    {210, "Gangs, Heists & Crime", "Gang: PTTY", "blip_gang_ptty", 0x8FD33D86u},
    {211, "Gangs, Heists & Crime", "Heist Prep", "blip_heist_prep", 0x467A5FBEu},
    {212, "Gangs, Heists & Crime", "Heist Scoping", "blip_heist_scoping", 0x9374CDCAu},
    {213, "Gangs, Heists & Crime", "Safe", "blip_robbery_safe", 0xC06E07FEu},
    {214, "Gangs, Heists & Crime", "Burglary", "blip_robbery_burglary", 0x1E03CCF0u},
    {215, "Gangs, Heists & Crime", "Robbery: ATM", "blip_robbery_atm", 0xAA308ADCu},
    {216, "Gangs, Heists & Crime", "Cash Register", "blip_robbery_cash_till", 0x4F8C903Fu},
    {217, "Gangs, Heists & Crime", "CCTV Camera", "blip_robbery_cctv", 0x9B7DABD0u},
    {218, "Gangs, Heists & Crime", "Alarm", "blip_robbery_alarm", 0xC3075041u},
    {219, "Gangs, Heists & Crime", "Security Panel", "blip_robbery_security_panel", 0x283598EBu},
    {220, "Gangs, Heists & Crime", "Robbery Exit", "blip_robbery_exit", 0x3208FB7Au},
    {221, "Gangs, Heists & Crime", "Robbery Tip", "blip_tip_robbery", 0xB007109Cu},
    {222, "Gangs, Heists & Crime", "Stolen Goods", "blip_goods_stolen", 0xD8796010u},
    {223, "Gangs, Heists & Crime", "Drugs Pack", "blip_drugs_pack", 0xE33231C4u},
    {224, "Gangs, Heists & Crime", "Cash Bag", "blip_bag_cash", 0x4C465845u},
    {225, "Gangs, Heists & Crime", "Drug Bag", "blip_bag_drug", 0x8F37DFC4u},
    {226, "Gangs, Heists & Crime", "Jewelry Bag", "blip_bag_jewelry", 0x4DC7563Cu},
    {227, "Gangs, Heists & Crime", "Cash Stack", "blip_cash_bag", 0x290B09DEu},
    {228, "Gangs, Heists & Crime", "Cash Stash", "blip_cash_stash", 0xAFEECDDAu},
    {229, "Collectibles & Characters", "Message in a Bottle", "blip_collectible_bottle_message", 0x3A7ED353u},
    {230, "Collectibles & Characters", "Collectible Card", "blip_collectible_card", 0x9ADA7CC9u},
    {231, "Collectibles & Characters", "Magazine", "blip_collectible_magazine", 0x057447B2u},
    {232, "Collectibles & Characters", "Watch", "blip_collectible_watch", 0x366822CAu},
    {233, "Collectibles & Characters", "Photo Op", "blip_collectible_photo_op", 0xF3B6A9E6u},
    {234, "Collectibles & Characters", "Playlist", "blip_collectible_playlist", 0xC4C0CAFEu},
    {235, "Collectibles & Characters", "Kenton's Treasure", "blip_collectible_kentons_treasure", 0xA9748B72u},
    {236, "Collectibles & Characters", "Antique Statue", "blip_statue_antique", 0x6ABCD0C2u},
    {237, "Collectibles & Characters", "Jason", "blip_picker_jason", 0x929328BBu},
    {238, "Collectibles & Characters", "Lucia", "blip_picker_lucia", 0x333DF4FFu},
    {239, "Collectibles & Characters", "Jason & Lucia", "blip_picker_multi", 0xDE0C42FEu},
    {240, "Collectibles & Characters", "Health Icon", "blip_status_health", 0xAFA05722u},
    {241, "Collectibles & Characters", "Stamina Icon", "blip_status_stamina", 0x0CBC1A33u},
    {242, "Collectibles & Characters", "Focus Icon", "blip_status_focus", 0xE808C63Bu},
    {243, "Emojis & Fun", "Emoji: Fire", "blip_emoji_fire", 0xF2B6EEC8u},
    {244, "Emojis & Fun", "Emoji: Heart", "blip_emoji_heart", 0xC49FF1BEu},
    {245, "Emojis & Fun", "Emoji: Star", "blip_emoji_star", 0xF325A796u},
    {246, "Emojis & Fun", "Emoji: Diamond", "blip_emoji_diamond", 0x1FE55DC8u},
    {247, "Emojis & Fun", "Emoji: Alien", "blip_emoji_alien", 0x07D34CCBu},
    {248, "Emojis & Fun", "Emoji: Bomb", "blip_emoji_bomb", 0xB2F7259Bu},
    {249, "Emojis & Fun", "Emoji: Clown", "blip_emoji_clown", 0x710F6893u},
    {250, "Emojis & Fun", "Emoji: Devil", "blip_emoji_devil_red", 0x4DE7F2EDu},
    {251, "Emojis & Fun", "Emoji: Money", "blip_emoji_money", 0x71B8DA1Cu},
    {252, "Emojis & Fun", "Emoji: Beer", "blip_emoji_beer", 0xD5ABEFD4u},
    {253, "Emojis & Fun", "Emoji: Burger", "blip_emoji_burger", 0xB81342DFu},
    {254, "Emojis & Fun", "Emoji: Camera", "blip_emoji_camera", 0x0C2687CEu},
    {255, "Emojis & Fun", "Emoji: Gun", "blip_emoji_gun", 0xF2B1A1FAu},
    {256, "Emojis & Fun", "Emoji: Knife", "blip_emoji_knife", 0x48C08C98u},
    {257, "Emojis & Fun", "Emoji: Police Officer", "blip_emoji_police_officer", 0x453F8172u},
    {258, "Emojis & Fun", "Emoji: Poop", "blip_emoji_poop", 0xE79162AAu},
    {259, "Emojis & Fun", "Emoji: Sunglasses", "blip_emoji_sunglasses", 0xD15EB651u},
    {260, "Emojis & Fun", "Emoji: Thumbs Up", "blip_emoji_thumbs_up", 0x157912EFu},
    {261, "Emojis & Fun", "Emoji: 100", "blip_emoji_100", 0x34F81374u},
    {262, "Emojis & Fun", "Emoji: Party", "blip_emoji_party", 0x2A44FC3Bu},
};

constexpr int kIconCount = int(sizeof(kIconCatalog) / sizeof(kIconCatalog[0]));

std::string toLowerAscii(const std::string& s) {
    std::string r = s;
    for (char& c : r) {
        if (c >= 'A' && c <= 'Z') c = char(c + 32);
    }
    return r;
}

std::string trimAscii(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    size_t b = s.size();
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

bool parseHex32(const std::string& s, uint32_t* out) {
    if (s.size() <= 2 || s[0] != '0' || (s[1] != 'x' && s[1] != 'X')) return false;
    char* end = nullptr;
    const unsigned long v = std::strtoul(s.c_str() + 2, &end, 16);
    if (!end || *end != '\0') return false;
    *out = uint32_t(v);
    return true;
}

bool parseDecInt(const std::string& s, int* out) {
    if (s.empty()) return false;
    for (char c : s) {
        if (c < '0' || c > '9') return false;
    }
    char* end = nullptr;
    const long v = std::strtol(s.c_str(), &end, 10);
    if (!end || *end != '\0') return false;
    *out = int(v);
    return true;
}

}  // namespace

uint32_t joaat32(const std::string& s) {
    uint32_t h = 0;
    for (unsigned char c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<unsigned char>(c + 32);
        h += c;
        h += (h << 10);
        h ^= (h >> 6);
    }
    h += (h << 3);
    h ^= (h >> 11);
    h += (h << 15);
    return h;
}

int iconCatalogCount() { return kIconCount; }

const IconCatalogEntry& iconCatalogEntry(int index) {
    const int i = (index < 0 || index >= kIconCount) ? 0 : index;
    return kIconCatalog[i];
}

const IconCatalogEntry* findIconById(int id) {
    if (id < 0 || id >= kIconCount) return nullptr;
    if (kIconCatalog[id].id == id) return &kIconCatalog[id];
    for (int i = 0; i < kIconCount; ++i) {
        if (kIconCatalog[i].id == id) return &kIconCatalog[i];
    }
    return nullptr;
}

const IconCatalogEntry* findIconByHash(uint32_t hash) {
    for (int i = 0; i < kIconCount; ++i) {
        if (kIconCatalog[i].hash == hash) return &kIconCatalog[i];
    }
    return nullptr;
}

int findIconIdByToken(const std::string& token) {
    const std::string s = toLowerAscii(trimAscii(token));
    if (s.empty() || s == "default" || s == "none") return 0;

    int num = -1;
    if (parseDecInt(s, &num)) {
        return findIconById(num) ? num : -1;
    }

    uint32_t hexHash = 0;
    if (parseHex32(s, &hexHash)) {
        const IconCatalogEntry* e = findIconByHash(hexHash);
        return e ? e->id : -1;
    }

    // Exact internal blip_* name or joaat match against the catalog
    const uint32_t h = (s.rfind("blip_", 0) == 0) ? joaat32(s) : joaat32("blip_" + s);
    if (const IconCatalogEntry* e = findIconByHash(h)) return e->id;
    return -1;
}

bool parseIconSelector(int numericId, int* outId, std::string* outRaw) {
    if (!findIconById(numericId)) return false;
    if (outId) *outId = numericId;
    if (outRaw) outRaw->clear();
    return true;
}

bool parseIconSelector(const std::string& token, int* outId, std::string* outRaw) {
    const std::string t = trimAscii(token);
    const int id = findIconIdByToken(t);
    if (id >= 0) {
        if (outId) *outId = id;
        if (outRaw) outRaw->clear();
        return true;
    }
    uint32_t rawHash = 0;
    const std::string low = toLowerAscii(t);
    if (parseHex32(low, &rawHash) || low.rfind("blip_", 0) == 0) {
        if (outId) *outId = -1;
        if (outRaw) *outRaw = t;
        return true;
    }
    return false;
}

uint32_t resolveIconHash(int iconId, const std::string& iconRaw) {
    if (iconId >= 0) {
        if (const IconCatalogEntry* e = findIconById(iconId)) return e->hash;
    }
    const std::string s = toLowerAscii(trimAscii(iconRaw));
    if (s.empty() || s == "default" || s == "none") return 0;
    uint32_t rawHash = 0;
    if (parseHex32(s, &rawHash)) return rawHash;
    const int id = findIconIdByToken(s);
    if (id >= 0) {
        if (const IconCatalogEntry* e = findIconById(id)) return e->hash;
    }
    if (s.rfind("blip_", 0) == 0) return joaat32(s);
    return joaat32("blip_" + s);
}

std::string iconDisplayName(int iconId, const std::string& iconRaw) {
    if (iconId >= 0) {
        if (const IconCatalogEntry* e = findIconById(iconId)) return e->displayName;
    }
    return iconRaw.empty() ? "Style Default" : iconRaw;
}

std::string formatIconCatalogText() {
    std::ostringstream ss;
    ss << "# leaveret's QoL - Supported GTA VI (build 1.0.2.1) Map Marker Icons\n";
    ss << "# ------------------------------------------------------------------\n";
    ss << "# Usage:\n";
    ss << "#   - Default icon for new markers: set \"blip_icon\" in config.json to an ID below (e.g. 1).\n";
    ss << "#   - Per-marker icon: edit \"icon\" on any marker in markers.json (hot-reloads live in ~1.5 s).\n";
    ss << "#   - ID 0 uses the blip style's own default icon.\n";
    ss << "#   - Advanced: you may also pass any raw \"0xXXXXXXXX\" sprite hash or \"blip_*\" name\n";
    ss << "#     (GTA VI 1.0.2.1 contains 1,161 named sprites in blips.#td / blip_data.#mt).\n";
    ss << "#\n";
    ss << "#  ID | Name                      | Game Sprite                         | Hash\n";
    ss << "# ----+---------------------------+-------------------------------------+-----------\n";

    const char* lastCat = nullptr;
    for (int i = 0; i < kIconCount; ++i) {
        const IconCatalogEntry& e = kIconCatalog[i];
        if (!lastCat || std::strcmp(lastCat, e.category) != 0) {
            lastCat = e.category;
            ss << "\n# === " << e.category << " ===\n";
        }
        char line[192];
        const char* gname = (e.gameName && e.gameName[0]) ? e.gameName : "(unnamed live 1.0.2.1)";
        std::snprintf(line, sizeof line, "  %3d | %-25s | %-35s | 0x%08X\n",
                      e.id, e.displayName, gname, e.hash);
        ss << line;
    }
    return ss.str();
}

bool writeIconCatalogFile(const std::string& path) {
    if (path.empty()) return false;
    std::ofstream f(path, std::ios::out | std::ios::binary | std::ios::trunc);
    if (!f) return false;
    const std::string body = formatIconCatalogText();
    f.write(body.data(), static_cast<std::streamsize>(body.size()));
    return f.good();
}

}  // namespace lqol
