#include <windows.h>
#include "launcher/install.h"
#include "launcher/music.h"
#include "launcher/util.h"
#include "platform/paths.h"
#include "platform/linux/host.h"
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <unistd.h>
#if defined(__APPLE__)
#include <SDL3/SDL.h>
#endif

namespace {
struct Progress:install::Listener {
    int last=-1;
    void phase(const std::wstring &text)override{fprintf(stderr,"%s\n",util::narrow(text).c_str());last=-1;}
    void progress(uint64_t done,uint64_t total)override{
        int percent=total?(int)(done*100/total):0;
        if(percent!=last && percent%10==0){fprintf(stderr,"%d%%\n",percent);last=percent;}
    }
};
void help()
{
#if defined(__APPLE__)
    puts("Open Tourist 3 macOS launcher\n"
#else
    puts("Open Tourist 3 Linux launcher\n"
#endif
         "  gt3launcher --install <disc.iso|disc.chd> [--data-root <folder>] [--play]\n"
         "  gt3launcher --disc <disc.iso|disc.chd> [--data-root <folder>] [--play]\n"
         "  gt3launcher --play [--data <installed data folder>]\n"
         "  gt3launcher --add-songs <disc.iso|disc.chd|data folder> [--data <data folder>]\n"
         "  gt3launcher --songs [--data <data folder>]\n\n"
         "--install extracts and converts your disc. --disc prepares direct disc playback.\n"
         "--add-songs adds the race songs of another version's disc to the version in use,\n"
         "so that one play list has both soundtracks. --songs lists the race songs.\n"
         "Game settings and controller bindings are available in the game's F2 menu.");
}
#if defined(__APPLE__)
// Opened as an application (from the Finder, the Dock or a disc image dropped
// on its icon): play the registered disc, or ask for the disc image first.
struct Choice {std::string file;bool done=false;};
void chosen(void *user,const char *const *files,int)
{
    auto *choice=static_cast<Choice *>(user);
    if(files && files[0])choice->file=files[0];
    choice->done=true;
}
std::string disc_from_user(bool registered)
{
    if(!SDL_Init(SDL_INIT_VIDEO|SDL_INIT_EVENTS))return {};
    Choice choice;
    // A disc image opened with the application arrives as a dropped file.
    const Uint64 until=SDL_GetTicks()+(registered?400:150);
    while(SDL_GetTicks()<until && choice.file.empty()){
        SDL_Event event;
        while(SDL_PollEvent(&event))if(event.type==SDL_EVENT_DROP_FILE && event.drop.data)choice.file=event.drop.data;
        SDL_Delay(10);
    }
    if(choice.file.empty() && !registered){
        const SDL_MessageBoxButtonData buttons[]={{SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT,1,"Choose Disc Image..."},
            {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT,0,"Quit"}};
        const SDL_MessageBoxData box={SDL_MESSAGEBOX_INFORMATION,nullptr,"Open Tourist 3",
            "Open Tourist 3 plays your own Gran Turismo 3 disc.\n\nChoose its disc image (ISO or CHD). "
            "The image stays where it is and is read from there each time you play.",2,buttons,nullptr};
        int button=0;
        if(SDL_ShowMessageBox(&box,&button) && button==1){
            const SDL_DialogFileFilter filters[]={{"Disc images","iso;chd"},{"All files","*"}};
            SDL_ShowOpenFileDialog(chosen,&choice,nullptr,filters,2,nullptr,false);
            while(!choice.done){SDL_PumpEvents();SDL_Delay(10);}
        }
    }
    SDL_Quit();
    return choice.file;
}
void failed(const std::string &text)
{
    fprintf(stderr,"%s\n",text.c_str());
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,"Open Tourist 3",text.c_str(),nullptr);
}
int open_application(int argc,char **argv)
{
    const bool registered=paths::init(argc,argv);
    const std::string image=disc_from_user(registered);
    const auto binary=linux_host::exe_folder()+"gt3pc_vk";
    if(!image.empty()) {
        std::wstring message;install::DiscFolder folder;
        const std::string root=std::filesystem::absolute(paths::game_dir()).lexically_normal().string();
        if(install::prepare_disc(util::widen(image),util::widen(root),&folder,&message)!=install::Result::ok) {
            failed(util::narrow(message));return 1;
        }
        const auto data=(std::filesystem::path(root)/"discs"/util::narrow(folder.name)).string();
        WritePrivateProfileStringA("Game","Data",data.c_str(),paths::engine_ini_path().c_str());
        execl(binary.c_str(),binary.c_str(),"--data",data.c_str(),(char *)nullptr);
    }else if(registered)execl(binary.c_str(),binary.c_str(),(char *)nullptr);
    else return 0;
    failed("Cannot start gt3pc_vk beside the launcher.");return 1;
}
#endif
}
int main(int argc,char **argv)
{
#if defined(__APPLE__)
    // (the Finder passes nothing, or its process serial number on old systems)
    if(argc==1 || (argc==2 && strncmp(argv[1],"-psn_",5)==0))return open_application(1,argv);
#endif
    std::string image,root,data,songsFrom;bool direct=false,play=false,listSongs=false;
    for(int i=1;i<argc;i++) {
        std::string arg=argv[i];
        if(arg=="--help"){help();return 0;}
        if(arg=="--play"){play=true;continue;}
        if(arg=="--songs"){listSongs=true;continue;}
        if((arg=="--install" || arg=="--disc" || arg=="--data-root" || arg=="--data" || arg=="--add-songs") && i+1<argc) {
            auto value=argv[++i];
            if(arg=="--install" || arg=="--disc"){image=value;direct=arg=="--disc";}
            else if(arg=="--add-songs")songsFrom=value;
            else if(arg=="--data-root")root=value;else data=value;
        }else{fprintf(stderr,"Unknown or incomplete argument: %s\n",arg.c_str());return 2;}
    }
    if(argc==1){help();return 0;}
    const bool registered=paths::init(argc,argv);
    if(root.empty())root=paths::game_dir();
    root=std::filesystem::absolute(root).lexically_normal().string();
    if(!image.empty()) {
        std::wstring message;install::Result result;
        if(direct) {
            install::DiscFolder folder;
            result=install::prepare_disc(util::widen(image),util::widen(root),&folder,&message);
            if(result==install::Result::ok)data=(std::filesystem::path(root)/"discs"/util::narrow(folder.name)).string();
        }else {
            iso9660::Image disc;install::DiscInfo info;bool wrong=false;
            if(!disc.open(util::widen(image),&message) || !install::check_disc(disc,&info,&message,&wrong)) {
                fprintf(stderr,"%s\n",util::narrow(message).c_str());return 1;
            }
            Progress progress;
            result=install::install_from_iso(util::widen(image),util::widen(root),progress,&message);
            if(result==install::Result::ok)data=(std::filesystem::path(root)/util::narrow(info.data)).string();
        }
        fprintf(stderr,"%s\n",util::narrow(message).c_str());
        if(result!=install::Result::ok)return 1;
        WritePrivateProfileStringA("Game","Data",data.c_str(),paths::engine_ini_path().c_str());
        printf("Ready: %s\n",data.c_str());
    }
    if(!songsFrom.empty() || listSongs) {
        // The version in use: the one just installed or prepared, --data's, else the registered one.
        if(data.empty()) {
            if(!registered){fprintf(stderr,"No game version yet: use --install or --disc first, or name its data folder with --data.\n");return 1;}
            data=paths::data_folder();
        }
        data=std::filesystem::absolute(data).lexically_normal().string();
        if(!songsFrom.empty()) {
            std::string from;std::wstring message;
            if(std::filesystem::is_directory(songsFrom))from=std::filesystem::absolute(songsFrom).lexically_normal().string();
            else {
                // A disc image: its small data folder is made as --disc makes it; the version in use stays.
                install::DiscFolder folder;
                if(install::prepare_disc(util::widen(songsFrom),util::widen(root),&folder,&message)!=install::Result::ok) {
                    fprintf(stderr,"%s\n",util::narrow(message).c_str());return 1;
                }
                from=(std::filesystem::path(root)/"discs"/util::narrow(folder.name)).string();
            }
            std::error_code error;
            if(std::filesystem::equivalent(from,data,error)){fprintf(stderr,"--add-songs needs another version than the one in use.\n");return 1;}
            Progress progress;
            const auto result=music::add_version_songs(util::widen(data),util::widen(from),progress,&message);
            fprintf(stderr,"%s\n",util::narrow(message).c_str());
            if(result!=install::Result::ok)return 1;
        }
        if(listSongs) {
            int number=0;
            for(const auto &song:music::race_songs(util::widen(data)))
                printf("%2d  %s - %s  (%s)\n",++number,util::narrow(music::from_ansi(song.title)).c_str(),
                    util::narrow(music::from_ansi(song.artist)).c_str(),song.file.c_str());
        }
    }
    if(play) {
        auto binary=linux_host::exe_folder()+"gt3pc_vk";
        if(data.empty())execl(binary.c_str(),binary.c_str(),(char *)nullptr);
        else execl(binary.c_str(),binary.c_str(),"--data",data.c_str(),(char *)nullptr);
        perror("Cannot start gt3pc_vk");return 1;
    }
    return 0;
}
