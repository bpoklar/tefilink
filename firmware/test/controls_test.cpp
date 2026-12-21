#include "controls.h"
#include "form.h"
#include <cassert>

int main() {
    ButtonState keys;
    using G = Gesture;
    assert(keys.update(1, 0, true) == G::None);
    assert(keys.update(0, 5, true) == G::None);
    assert(keys.update(1, 20, true) == G::None);
    assert(keys.update(1, 50, true) == G::None);
    assert(keys.update(0, 60, true) == G::None);
    assert(keys.update(0, 90, true) == G::Call);
    keys.update(1, 100, true);
    keys.update(1, 130, true);
    keys.requireRelease(); // The phone starts ringing while green is still down.
    assert(keys.update(0, 150, false) == G::None);
    assert(keys.update(0, 180, false) == G::None);
    keys.update(1, 220, false);
    keys.update(1, 250, false);
    keys.update(0, 260, false);
    assert(keys.update(0, 290, false) == G::Call);

    keys.update(3, 300, true);
    keys.update(3, 330, true);
    assert(keys.update(3, 5329, true) == G::None);
    assert(keys.update(3, 5330, true) == G::Setup);
    assert(keys.update(3, 5500, true) == G::None);
    keys.update(0, 5600, true);
    assert(keys.update(0, 5630, true) == G::None);
    keys.update(2, 0xfffffff0u, true);
    keys.update(2, 14, true);
    assert(keys.update(2, 8014, true) == G::Restart);

    std::string ssid, password, bad;
    const std::string body = "ssid=My+Wi%2BFi&password=a%26b%25%3D%23%21%40";
    assert(field(body, "ssid", ssid) && ssid == "My Wi+Fi");
    assert(field(body, "password", password) && password == "a&b%=#!@");
    assert(!field("password=%00", "password", bad));
    assert(!field("password=%zz", "password", bad));
    assert(!field("password=%", "password", bad));
    assert(!field("ssid=x", "password", bad));
}
