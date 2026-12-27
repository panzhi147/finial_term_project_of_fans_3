#pragma once
#include <string>
namespace spire { class RunState; struct GameCommand; struct StateSnapshotEnvelope; }
namespace spire::journal {
void open(bool console);
void openInDirectory(const std::string& dir, bool console = false);
void write(const std::string&);
void view(const std::string&);
void begin(const RunState&,bool continued=false,const std::string& room={});
void snapshot(const RunState&);
void leave(const std::string& reason);
void finish(const RunState&,bool abandoned=false);
void command(const GameCommand&,const std::string& result);
void envelope(const StateSnapshotEnvelope&);
}
