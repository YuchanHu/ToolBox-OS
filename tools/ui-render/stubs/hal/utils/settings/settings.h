#pragma once
#include <string>
#include <map>
#include <cstring>
extern bool preview_analog;
#define ESP_OK 0
#define ESP_ERR_NVS_NOT_FOUND -1
struct Settings {
    inline static std::map<std::string,std::string> storage;
    std::string ns;
    Settings(const std::string& name,bool=false):ns(name){}
    int GetInt(const char* key,int fallback=0){if(std::string(key)=="analog")return preview_analog;auto s=GetString(key);return s.empty()?fallback:std::stoi(s);}
    std::string GetString(const char* key,const std::string& fallback=""){auto it=storage.find(ns+key);return it==storage.end()?fallback:it->second;}
    int TrySetString(const char* key,const std::string& value){storage[ns+key]=value;return ESP_OK;}
    void SetInt(const char* key,int value){storage[ns+key]=std::to_string(value);}
    bool GetBool(const char* key,bool fallback=false){return GetInt(key,fallback);}
    void SetBool(const char* key,bool value){SetInt(key,value);}
    inline static bool fail_write=false, fail_commit=false;
    int GetBlob(const char* key,void* out,size_t* len){
        auto it=storage.find(ns+key);
        if(it==storage.end())return ESP_ERR_NVS_NOT_FOUND;
        if(*len<it->second.size())return -2;
        *len=it->second.size(); std::memcpy(out,it->second.data(),*len); return ESP_OK;
    }
    int SetBlob(const char* key,const void* data,size_t len){
        if(fail_write)return -2;
        if(!fail_commit)storage[ns+key]=std::string(static_cast<const char*>(data),len);
        return ESP_OK;
    }
    int TryEraseKey(const char* key){storage.erase(ns+key);return ESP_OK;}
    int Commit(){return fail_commit?-2:ESP_OK;}
};
