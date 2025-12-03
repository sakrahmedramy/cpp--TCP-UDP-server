#ifndef LOGGER_H
#define LOGGER_H
#include <string>
#include <fstream>
#include <mutex>
#include <ctime>
#include <sstream>
#include <iomanip>
using namespace std;

enum class LogLevel {
    DEBUG,
    INFO,
    WARNING,
    ERROR,
    CRITICAL
};

class Logger {
private:
    ofstream logFile;
    mutex logMutex;
    LogLevel currentLevel;
    
    string getCurrentTime() {
        auto now = time(nullptr);
        auto tm = *localtime(&now);
        ostringstream oss;
        oss << put_time(&tm, "%Y-%m-%d %H:%M:%S");
        return oss.str();
    }
    
    string levelToString(LogLevel level) {
        switch(level) {
            case LogLevel::DEBUG: return "DEBUG";
            case LogLevel::INFO: return "INFO";
            case LogLevel::WARNING: return "WARNING";
            case LogLevel::ERROR: return "ERROR";
            case LogLevel::CRITICAL: return "CRITICAL";
            default: return "UNKNOWN";
        }
    }
public:
    Logger(const string& filename = "server.log", LogLevel level = LogLevel::INFO) 
        : currentLevel(level) {
        logFile.open(filename, ios::app);
        if (!logFile.is_open()) {
            throw runtime_error("Failed to open log file");
        }
    }
    
    ~Logger() {
        if (logFile.is_open()) {
            logFile.close();
        }
    }
    
    void log(LogLevel level, const string& message) {
        if (level < currentLevel) return;
        
        lock_guard<mutex> lock(logMutex);
        logFile << "[" << getCurrentTime() << "] "
                << "[" << levelToString(level) << "] "
                << message << endl;
        logFile.flush();
    }
    
    void debug(const string& msg) { log(LogLevel::DEBUG, msg); }
    void info(const string& msg) { log(LogLevel::INFO, msg); }
    void warning(const string& msg) { log(LogLevel::WARNING, msg); }
    void error(const string& msg) { log(LogLevel::ERROR, msg); }
    void critical(const string& msg) { log(LogLevel::CRITICAL, msg); }
};

extern Logger globalLogger;

#endif 
