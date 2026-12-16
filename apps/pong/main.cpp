#include "darkstar/platform/ProgramMain.h"
#include "darkstar/sample/Config.h"
#include "darkstar/sample/Pong.h"

int main(int argc, char** argv) {
    return darkstar::platform::program_main(argc, argv, darkstar::sample::parse_pong_config,
                                            darkstar::sample::pong_cores, darkstar::sample::assemble_pong);
}
