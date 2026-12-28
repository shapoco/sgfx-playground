#include "scenes.hpp"

namespace demo {
const Scene SCENES[] = {
    {"CORRIDOR", 14, serversEnter, corridorUpdate, nullptr},
    {"RACKS", 22, serversEnter, rackUpdate, nullptr},
    {"INSIDE", 34, insideEnter, insideUpdate, nullptr},
    {"SPREAD", 8, serversEnter, redCorridorUpdate, nullptr},
    {"MONITOR", 14, monitorEnter, monitorUpdate, nullptr},
    {"PHONE", 14, phoneEnter, phoneUpdate, nullptr},
    {"TV", 14, livingEnter, tvUpdate, nullptr},
    {"STREET", 12, streetEnter, streetUpdate, nullptr},
    {"HAND", 24, phoneEnter, handUpdate, nullptr},
    {"LIVING", 8, livingEnter, livingUpdate, nullptr},
    {"WALKER", 9, streetEnter, walkerUpdate, nullptr},
    {"DINER", 9, dinerEnter, dinerUpdate, nullptr},
    {"TOWERS", 12, towersEnter, towersUpdate, nullptr},
    {"MOON", 12, moonEnter, moonUpdate, nullptr},
    {"CITY", 12, cityEnter, cityUpdate, nullptr},
    {"EARTH", 32, earthEnter, earthUpdate, nullptr},
    {"TITLE", 12, titleEnter, titleUpdate, titleDraw},
};
const int SCENE_COUNT = sizeof(SCENES) / sizeof(SCENES[0]);
}  // namespace demo
