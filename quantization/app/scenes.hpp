#ifndef SCENES_HPP
#define SCENES_HPP

#include "core.hpp"

namespace demo {
void serversEnter(Ctx &c);
void corridorUpdate(Ctx &c, float t);
void rackUpdate(Ctx &c, float t);
void redCorridorUpdate(Ctx &c, float t);
void insideEnter(Ctx &c);
void insideUpdate(Ctx &c, float t);
void monitorEnter(Ctx &c);
void monitorUpdate(Ctx &c, float t);
void phoneEnter(Ctx &c);
void phoneUpdate(Ctx &c, float t);
void handUpdate(Ctx &c, float t);
void livingEnter(Ctx &c);
void tvUpdate(Ctx &c, float t);
void livingUpdate(Ctx &c, float t);
void streetEnter(Ctx &c);
void streetUpdate(Ctx &c, float t);
void walkerUpdate(Ctx &c, float t);
void towersEnter(Ctx &c);
void towersUpdate(Ctx &c, float t);
void dinerEnter(Ctx &c);
void dinerUpdate(Ctx &c, float t);
void titleEnter(Ctx &c);
void titleUpdate(Ctx &c, float t);
void titleDraw(Ctx &c, const g2::Surface &strip, int y, int rows, int core);
void moonEnter(Ctx &c);
void moonUpdate(Ctx &c, float t);
void cityEnter(Ctx &c);
void cityUpdate(Ctx &c, float t);
void earthEnter(Ctx &c);
void earthUpdate(Ctx &c, float t);
}  // namespace demo

#endif
