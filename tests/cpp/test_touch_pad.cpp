// Los controles táctiles se van con un mando de verdad y vuelven sin él. Mandos virtuales de SDL, sin ventana.
#include "../../third_party/PS2Recomp/ps2xRuntime/src/lib/host_sdl3.cpp"

// Lo que ponen los otros archivos del runtime.
std::atomic<bool> g_ps2xPaused{false}, g_ps2xPillar{false}, g_ps2xHudMenu{false};
std::atomic<int> g_ps2xGait{0};
std::atomic<float> g_ps2xMovieRows{0.0f}, g_ps2xImageAR{0.0f}, g_ps2xPillarAR{0.0f}, g_ps2xHudX{1.0f};
uint16_t ps2PadHeldMask() { return 0; }
namespace ps2x::net {
bool active() { return false; }
int side() { return 0; }
Phase phase() { return Phase::Playing; }
}  // namespace ps2x::net

namespace {
int bad = 0;
void check(bool ok, const char *what) { if (!ok) { std::printf("%s\n", what); ++bad; } }

SDL_JoystickID plug(bool sticks) {
    SDL_VirtualJoystickDesc d;
    SDL_INIT_INTERFACE(&d);
    d.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    d.naxes = sticks ? SDL_GAMEPAD_AXIS_COUNT : 0;
    d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    d.name = sticks ? "mando" : "lector de huellas";
    return SDL_AttachVirtualJoystick(&d);
}

void finger(SDL_EventType type, SDL_FingerID id, float x, float y) {
    SDL_Event e{};
    e.type = type;
    e.tfinger.fingerID = id, e.tfinger.x = x, e.tfinger.y = y;
    SDL_PushEvent(&e);
}

void pump(int n = 3) { while (n-- > 0) HostSdl3::PumpEvents(), SDL_Delay(5); }
bool clean() { return g_heldMask == 0u && g_sticks[2] == 0x80 && g_sticks[3] == 0x80 && !g_hasStick && !g_hasDpad && g_fingersDown == 0; }
void press(SDL_GamepadButton b, bool down) { SDL_SetJoystickVirtualButton(SDL_GetGamepadJoystick(g_pad), b, down); }
}  // namespace

int main() {
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if (!SDL_Init(SDL_INIT_EVENTS | SDL_INIT_GAMEPAD)) return std::printf("%s\n", SDL_GetError()), 1;
    g_aspect = 2.22f;
    g_ps2xMenu = 0;
    pump();
    if (g_pad) return std::printf("hay un mando conectado: la prueba no vale\n"), 0;

    // En pleno partido: un dedo en la palanca y otro en START; se conecta el mando y nada queda pegado.
    finger(SDL_EVENT_FINGER_DOWN, 1, 0.2f, 0.6f), finger(SDL_EVENT_FINGER_MOTION, 1, 0.3f, 0.6f), finger(SDL_EVENT_FINGER_DOWN, 2, 0.955f, 0.055f);
    pump();
    check((g_heldMask & PAD_START) && g_fingersDown == 2, "sin mando el toque no llega");
    SDL_JoystickID pad = plug(true);
    pump();
    check(touchHidden(), "el mando no esconde los controles");
    check(clean(), "al conectar queda algo pegado");

    // Con el mando ya usado, la pantalla no responde.
    press(SDL_GAMEPAD_BUTTON_SOUTH, true), pump();
    check(g_heldMask == PAD_CROSS, "el boton de abajo no es X");
    finger(SDL_EVENT_FINGER_UP, 1, 0.3f, 0.6f), finger(SDL_EVENT_FINGER_UP, 2, 0.955f, 0.055f), finger(SDL_EVENT_FINGER_DOWN, 3, 0.955f, 0.055f), pump();
    check(touchHidden() && g_heldMask == PAD_CROSS, "la pantalla responde con el mando puesto");

    // Se desconecta con la X apretada y un dedo encima: vuelven los controles, limpios, y el siguiente toque sirve.
    SDL_DetachVirtualJoystick(pad), pump();
    check(!g_pad && !touchHidden() && clean(), "al desconectar no vuelve limpio");
    finger(SDL_EVENT_FINGER_UP, 3, 0.955f, 0.055f), finger(SDL_EVENT_FINGER_DOWN, 4, 0.955f, 0.055f), pump();
    check(g_heldMask & PAD_START, "al desconectar no responde la pantalla");
    finger(SDL_EVENT_FINGER_UP, 4, 0.955f, 0.055f), SDL_Delay(80), pump();
    check(clean(), "el toque queda pegado");

    // Un aparato que no es mando no los esconde ni frena la palanca táctil; uno de verdad que llega después, sí.
    SDL_JoystickID fake = plug(false);
    finger(SDL_EVENT_FINGER_DOWN, 5, 0.2f, 0.6f), finger(SDL_EVENT_FINGER_MOTION, 5, 0.3f, 0.6f), pump();
    check(!touchHidden() && g_sticks[2] > 200, "un aparato falso quita los controles");
    pad = plug(true), pump();
    check(touchHidden() && clean(), "el mando de verdad no reemplaza al falso");

    // Mando sin usar todavía: tocar la pantalla trae los controles; usarlo los vuelve a quitar.
    finger(SDL_EVENT_FINGER_DOWN, 6, 0.2f, 0.6f), finger(SDL_EVENT_FINGER_UP, 6, 0.2f, 0.6f), pump();
    check(!touchHidden() && clean(), "tocar no los trae de vuelta");
    press(SDL_GAMEPAD_BUTTON_EAST, true), pump();
    check(touchHidden() && g_heldMask == PAD_CIRCLE, "usar el mando no los quita");

    // Dos mandos: si se va el que está en uso, sigue el otro.
    plug(true), pump();
    SDL_DetachVirtualJoystick(pad), pump();
    check(touchHidden() && clean(), "el segundo mando no toma el lugar");
    SDL_DetachVirtualJoystick(fake), pump();
    check(touchHidden(), "desconectar otro aparato cambia algo");
    SDL_Quit();
    return bad;
}
