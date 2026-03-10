CXX = g++ -std=c++17
INCLUDES = -I../../include -I../../../include

all: action_daemon mock_pilot

action_daemon: action_daemon.cc
	$(CXX) $(INCLUDES) -o action_daemon action_daemon.cc

mock_pilot: mock_pilot.cc
	$(CXX) $(INCLUDES) -o mock_pilot mock_pilot.cc

clean:
	rm -f action_daemon mock_pilot
