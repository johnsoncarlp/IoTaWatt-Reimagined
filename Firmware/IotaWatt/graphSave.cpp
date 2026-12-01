 #include "IotaWatt.h"

#include <new>
#define graphDir "graphs"
#define GRAPH_FILE_MAX 8192            // bigger than any graph the pages save
#define GRAPH_CHUNK    1024
String hashName(const char* name);

void handleGraphCreate(){
  File graphFile = SD.open(graphDir);
  if(graphFile){
    if( ! graphFile.isDirectory()){
      graphFile.close();
      SD.remove(graphDir);
      SD.mkdir(graphDir);
    }
  }
  else {
    SD.mkdir(graphDir);
  }
  
  trace(T_uploadGraph,11);
  if(server.arg("data").length() > GRAPH_FILE_MAX){       // the lists skip bigger files
    server.send(413, txtPlain_P, F("Graph too large."));
    return;
  }
  DynamicJsonBuffer Json;
  JsonObject& graph = Json.parseObject(server.arg("data"));
  String filePath = graphDir;
  String fileName = hashName(graph["name"].as<char*>());
  filePath += "/" + fileName + ".txt";
  SD.remove(filePath);
  graphFile = SD.open(filePath, FILE_WRITE);
  if( ! graphFile){
    server.send(500, txtPlain_P, F("Couldn't create file."));
    return;
  } 
  graphFile.write(server.arg("data").c_str());
  graphFile.close();
  String response(F("{\"success\":true,\"message\":\"graph saved id:"));
  response += fileName + "\"}";
  server.send(200, appJson_P, response);  
  return;
}

        // A graph id is its file name in /graphs, as the lists send it: the name hashName() gives
        // (base64 letters) and ".txt". Anything else, "../" above all, is refused.

static bool graphIdValid(const String& id){
  int dot = id.length() - 4;
  if(dot < 1 || dot > 16 || ! id.substring(dot).equalsIgnoreCase(F(".txt"))) return false;
  for(int i = 0; i < dot; i++){
    char c = id[i];
    if( ! isalnum((unsigned char)c) && c != '+' && c != '-' && c != '_' && c != '=') return false;
  }
  return true;
}

void handleGraphDelete(){
  String filePath = graphDir;
  String fileName = server.arg("id");
  if( ! graphIdValid(fileName)){
    server.send(400, txtPlain_P, F("Invalid graph id."));
    return;
  }
  filePath += "/" + fileName;
  SD.remove(filePath);
  server.send(200, txtJson_P, F("{\"success\":true,\"message\":\"deleted\"}"));
}

        // The graph lists are streamed in chunks, not built whole in one String: a dozen graphs, or one
        // big file, ran the heap out and restarted the device. Each file is read into a buffer of its
        // own size only if it is no bigger than any graph the pages save, and the allocation is checked;
        // other files are skipped.

static void sendGraphList(bool (*list)(File& file, char* contents, uint32_t size, String& response)){
  File directory = SD.open(graphDir);
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, appJson_P, "");
  String response = "[";
  bool first = true;
  if(directory && directory.isDirectory()){
    File graphFile;
    while((graphFile = directory.openNextFile())){
      yield();                            // skipped files send nothing: keep the watchdog fed
      uint32_t fileSize = graphFile.size();
      char* bufr = fileSize <= GRAPH_FILE_MAX ? new (std::nothrow) char[fileSize + 1] : nullptr;
      if(bufr){
        int got = graphFile.read((uint8_t*)bufr, fileSize);
        fileSize = got > 0 ? got : 0;     // -1 on a card read error
        bufr[fileSize] = 0;
        unsigned int before = response.length();
        if( ! first) response += ',';
        if(list(graphFile, bufr, fileSize, response)) first = false;
        else response.remove(before);     // nothing listed: drop the comma
        delete[] bufr;
      }
      graphFile.close();
      if(response.length() >= GRAPH_CHUNK){
        server.sendContent(response);
        response = "";
      }
    }
  }
  if(directory) directory.close();
  response += ']';
  server.sendContent(response);
  server.sendContent("");
}

static void addGraphId(String& response, File& file){
  response += ",\"id\":\"";
  response += file.name();
  response += "\"}";
}

        // Graphs with a "start" (graph2): the whole file, with its id.

static bool listGraph(File& file, char* contents, uint32_t size, String& response){
  if(size < 10) return false;                   // too short to hold "start"
  contents[size - 1] = 0;                       // drop the closing brace, addGraphId puts it back
  if( ! strstr(contents, "\"start\"")) return false;
  if(response.length()) server.sendContent(response);   // (an empty chunk would end the reply)
  response = "";
  server.sendContent(contents);                 // the graph itself straight from its buffer: no second copy
  addGraphId(response, file);
  return true;
}

void handleGraphGetall(){
  sendGraphList(listGraph);
}

        // Graphs without "start" (graph): name and id. The name is written as JSON, escaped (a '"' in a
        // name broke the list).

static bool listGraphPlus(File& file, char* contents, uint32_t size, String& response){
  DynamicJsonBuffer Json;
  JsonObject& graph = Json.parseObject(contents);
  if( ! graph.success() || graph.containsKey(F("start"))) return false;
  JsonVariant nameVar = graph[F("name")];
  if( ! nameVar.is<const char*>()) return false;
  response += "{\"name\":";
  nameVar.printTo(response);
  addGraphId(response, file);
  return true;
}

void handleGraphGetallplus(){
  sendGraphList(listGraphPlus);
}
