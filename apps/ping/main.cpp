#include "darkstar/platform/ProgramMain.h"
#include "darkstar/sample/Config.h"
#include "darkstar/sample/Ping.h"

int main(int argc, char** argv) {
    return darkstar::platform::program_main(argc, argv, darkstar::sample::parse_ping_config,
                                            darkstar::sample::ping_cores, darkstar::sample::assemble_ping);
}
