#include <xcb/xcb.h>
#include <xcb/res.h>
#include <cstdlib>
#include <iostream>
int main(int argc, char **argv)
{
    if (argc != 2) return 2;
    auto *connection = xcb_connect(nullptr, nullptr);
    const xcb_res_client_id_spec_t specification{static_cast<uint32_t>(std::strtoul(argv[1], nullptr, 10)), XCB_RES_CLIENT_ID_MASK_LOCAL_CLIENT_PID};
    auto *reply = xcb_res_query_client_ids_reply(connection, xcb_res_query_client_ids(connection, 1, &specification), nullptr);
    uint32_t pid = 0;
    if (reply) {
        auto iterator = xcb_res_query_client_ids_ids_iterator(reply);
        while (iterator.rem) {
            auto *value = iterator.data;
            if ((value->spec.mask & XCB_RES_CLIENT_ID_MASK_LOCAL_CLIENT_PID) && value->length == sizeof(uint32_t))
                pid = xcb_res_client_id_value_value(value)[0];
            xcb_res_client_id_value_next(&iterator);
        }
    }
    std::free(reply);
    xcb_disconnect(connection);
    if (!pid) return 1;
    std::cout << pid;
}
