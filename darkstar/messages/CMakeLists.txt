# Codecs for ITCH, MoldUDP64, SoupBinTCP and OUCH. There is no globbing so list each new file here
darkstar_component(messages
  SOURCES Itch.cpp Text.cpp
  TESTS Fields_test.cpp ItchBook_test.cpp ItchReference_test.cpp)
