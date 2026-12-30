// SPDX-License-Identifier: GPL-3.0-or-later
#include "orm/EditorLibrary.h"
#include "orm/Text.h"

#include <chrono>
#include <fstream>
#include <mutex>
#include <stdexcept>
#include <utility>

#ifdef _WIN32
#include <Windows.h>
#endif

namespace orm::editor::library {
namespace {
namespace fs=std::filesystem;

std::mutex fileLock;
constexpr std::size_t maxDocuments=256,maxEntries=4096,maxIdentity=1024;
struct Format {
    const char* folder;
    const char* suffix;
    char tag;
    std::uint32_t limit;
};

// Count Unicode scalar values, rejecting overlong encodings, surrogates,
// control characters and incomplete sequences before converting a path.
bool validText(std::string_view text,std::size_t limit)
{
    if (text.empty() || text.size()>limit*4) return false;
    std::size_t count{};
    while (!text.empty()) {
        const auto first=static_cast<unsigned char>(text.front());
        const unsigned width=first<0x80 ? 1 : first<0xc2 ? 0 : first<0xe0 ? 2 : first<0xf0 ? 3 : first<=0xf4 ? 4 : 0;
        if (!width || width>text.size() || ++count>limit) return false;
        std::uint32_t c=width==1 ? first : first & (0x7fu>>width);
        for (unsigned i=1;i<width;++i) {
            const auto next=static_cast<unsigned char>(text[i]);
            if ((next&0xc0)!=0x80) return false;
            c=(c<<6)|(next&0x3f);
        }
        if ((width==3 && c<0x800) || (width==4 && c<0x10000) || c>0x10ffff ||
            (c>=0xd800 && c<=0xdfff) || c<32 || (c>=0x7f && c<=0x9f)) return false;
        text.remove_prefix(width);
    }
    return true;
}

Format format(Kind kind,std::string_view identity)
{
    if (identity.size()>maxIdentity || !validText(identity,maxIdentity))
        throw std::invalid_argument("Invalid race or sex for this library.");
    switch (kind) {
    case Kind::look: return {"Looks",".ormlook",'L',32u<<20};
    case Kind::sculpt: return {"Projects",".ormsculpt",'S',64u<<20};
    }
    throw std::invalid_argument("Unknown library type.");
}

bool validName(std::string_view name)
{
    if (!validText(name,48) || name.front()==' ' || name.back()==' ' || name.back()=='.' ||
        name.find_first_of("/\\:*?\"<>|")!=name.npos) return false;
    // Windows also recognizes devices before extensions and after trimming
    // spaces. COM and LPT accept superscript digits as device numbers.
    const auto stem=lower(trim(name.substr(0,name.find('.'))));
    for (const auto device:{"con","aux","prn","nul","conin$","conout$","clock$"})
        if (stem==device) return false;
    if (stem.starts_with("com") || stem.starts_with("lpt")) {
        const auto n=std::string_view(stem).substr(3);
        if ((n.size()==1 && n[0]>='0' && n[0]<='9') ||
            n=="\xc2\xb9" || n=="\xc2\xb2" || n=="\xc2\xb3") return false;
    }
    return true;
}

fs::path filename(const Format& fmt,std::string_view name)
{
    if (!validName(name)) throw std::invalid_argument("Choose a valid file name of 1 to 48 characters.");
    fs::path path{std::u8string(name.begin(),name.end())};
    path+=fmt.suffix;
    return path;
}

bool direct(const fs::path& path)
{
#ifdef _WIN32
    const auto flags=GetFileAttributesW(path.c_str());
    return flags!=INVALID_FILE_ATTRIBUTES && !(flags&FILE_ATTRIBUTE_REPARSE_POINT);
#else
    return !fs::is_symlink(fs::symlink_status(path));
#endif
}

fs::path directory(const fs::path& root,const Format& fmt,bool create)
{
    if (!root.is_absolute()) throw std::invalid_argument("Invalid library root.");
    auto path=root.root_path();
    const auto check=[&] {
        if (!fs::is_directory(fs::symlink_status(path)) || !direct(path))
            throw std::runtime_error("Library folders must be real directories without links.");
    };
    check();
    for (const auto& part:root.relative_path()) {
        if (part=="..") throw std::invalid_argument("Invalid library root.");
        path/=part;
        check();
    }
    for (const auto folder:{"Data","SKSE","Plugins","CharGen","OpenRaceMenu",fmt.folder}) {
        path/=folder;
        if (fs::symlink_status(path).type()==fs::file_type::not_found) {
            if (!create) return {};
            fs::create_directory(path);
        }
        check();
    }
    return path;
}

// Little-endian version 1 envelope. Independent header and payload checks
// keep listing bounded even when a folder contains large Sculpt projects.
constexpr std::string_view magic="ORMLIB\x01";
constexpr std::size_t fixed=20;
std::uint32_t checksum(std::string_view data)
{
    std::uint32_t value=2166136261u;
    for (unsigned char c:data) value=(value^c)*16777619u;
    return value;
}

void append(std::string& data,std::uint32_t value)
{
    for (unsigned i=0;i<32;i+=8) data.push_back(static_cast<char>((value>>i)&255u));
}

std::uint32_t number(std::string_view data,std::size_t offset)
{
    std::uint32_t value{};
    for (unsigned i=0;i<4;++i)
        value|=std::uint32_t{static_cast<unsigned char>(data[offset+i])}<<(i*8);
    return value;
}

std::string header(const Format& fmt,std::string_view identity,std::string_view bytes)
{
    std::string result(magic);
    result+=fmt.tag;
    append(result,static_cast<std::uint32_t>(identity.size()));
    append(result,static_cast<std::uint32_t>(bytes.size()));
    append(result,checksum(bytes));
    result+=identity;
    append(result,checksum(result));
    return result;
}

struct Document {
    std::uint32_t stamp{};
    std::string bytes;
};

Document read(const fs::path& path,const Format& fmt,std::string_view identity,bool full)
{
    if (!fs::is_regular_file(fs::symlink_status(path)) || !direct(path) || fs::hard_link_count(path)!=1)
        throw std::runtime_error("Library file is missing, linked or not a regular file.");
    std::ifstream input(path,std::ios::binary);
    std::string head(fixed,'\0');
    if (!input.read(head.data(),fixed) || !head.starts_with(magic) || head[7]!=fmt.tag)
        throw std::runtime_error("Unrecognized library file or version.");
    const auto idSize=number(head,8),size=number(head,12),expected=number(head,16);
    if (!idSize || idSize>maxIdentity || !size || size>fmt.limit || fs::file_size(path)!=fixed+idSize+4+size)
        throw std::runtime_error("Invalid library file size.");
    head.resize(fixed+idSize+4);
    if (!input.read(head.data()+fixed,idSize+4) ||
        checksum(std::string_view(head).substr(0,fixed+idSize))!=number(head,fixed+idSize))
        throw std::runtime_error("Damaged library header.");
    if (std::string_view(head).substr(fixed,idSize)!=identity)
        throw std::runtime_error("That name belongs to another race or sex. Choose another name.");
    Document doc;
    doc.stamp=number(head,fixed+idSize);
    if (full) {
        doc.bytes.resize(size);
        if (!input.read(doc.bytes.data(),size) || input.peek()!=std::char_traits<char>::eof() ||
            checksum(doc.bytes)!=expected) throw std::runtime_error("Damaged library data.");
    }
    return doc;
}

template<class Visit>
std::size_t scan(const fs::path& folder,const Format& fmt,Visit visit)
{
    std::size_t entries{},documents{};
    for (const auto& entry:fs::directory_iterator(folder)) {
        if (++entries>maxEntries) throw std::runtime_error("Too many files in the library folder.");
        try {
            const auto text=entry.path().filename().u8string();
            std::string name(text.begin(),text.end());
            if (!lower(name).ends_with(fmt.suffix)) continue;
            ++documents;
            name.resize(name.size()-std::string_view(fmt.suffix).size());
            if (validName(name)) visit(entry.path(),name);
        } catch (const std::runtime_error&) {
            // A damaged, foreign or disappearing neighbor cannot hide other documents.
        }
    }
    return documents;
}
} // namespace

std::vector<std::string> list(const fs::path& root,Kind kind,std::string_view identity)
try {
    const auto fmt=format(kind,identity);
    std::scoped_lock lock(fileLock);
    const auto folder=directory(root,fmt,false);
    std::vector<std::string> names;
    if (folder.empty()) return names;
    scan(folder,fmt,[&](const auto& path,const auto& name) {
        if (names.size()>=maxDocuments) return;
        (void)read(path,fmt,identity,false);
        names.push_back(name);
    });
    std::ranges::sort(names);
    return names;
} catch (const fs::filesystem_error&) {
    throw std::runtime_error("Cannot read the library folder.");
}

std::string load(const fs::path& root,Kind kind,std::string_view identity,std::string_view name)
try {
    const auto fmt=format(kind,identity);
    const auto file=filename(fmt,name);
    std::scoped_lock lock(fileLock);
    const auto folder=directory(root,fmt,false);
    if (folder.empty()) throw std::runtime_error("Library file not found.");
    return read(folder/file,fmt,identity,true).bytes;
} catch (const fs::filesystem_error&) {
    throw std::runtime_error("Cannot read the library file.");
}

Save save(const fs::path& root,Kind kind,std::string_view identity,
    std::string_view name,std::string_view bytes,bool overwrite,Confirmation* prompt)
try {
    const auto confirmed=prompt ? std::exchange(*prompt,Confirmation{}) : Confirmation{};
    const auto fmt=format(kind,identity);
    const auto file=filename(fmt,name);
    if (bytes.empty() || bytes.size()>fmt.limit) throw std::invalid_argument("Empty or oversized library data.");
    std::scoped_lock lock(fileLock);
    const auto folder=directory(root,fmt,true);
    const auto path=folder/file;
    const bool present=fs::symlink_status(path).type()!=fs::file_type::not_found;
    const auto first=header(fmt,identity,bytes);
    std::uint32_t previous{};
    if (overwrite && (!prompt || !present))
        throw std::runtime_error("The file changed. Save again to confirm.");
    if (present) {
        previous=read(path,fmt,identity,true).stamp;
        const Confirmation request{path,previous,number(first,first.size()-4)};
        if (!overwrite) {
            if (prompt) *prompt=request;
            return Save::exists;
        }
        if (confirmed!=request)
            throw std::runtime_error("The file or your edits changed. Review the overwrite again.");
    } else if (scan(folder,fmt,[](const auto&,const auto&){})>=maxDocuments)
        throw std::runtime_error("This library folder already contains 256 documents.");

    static auto token=std::chrono::steady_clock::now().time_since_epoch().count();
    const auto temp=folder/(".orm-library-"+std::to_string(++token)+".tmp");
    std::ofstream output(temp,std::ios::binary|std::ios::noreplace);
    if (!output) throw std::runtime_error("Cannot create a temporary library file.");
    try {
        output.write(first.data(),static_cast<std::streamsize>(first.size()));
        output.write(bytes.data(),static_cast<std::streamsize>(bytes.size()));
        output.close();
        if (!output) throw std::runtime_error("Library write failed. Check free disk space.");
        if (present && read(path,fmt,identity,false).stamp!=previous)
            throw std::runtime_error("The library file changed. Review it again.");
#ifdef _WIN32
        if (!MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_WRITE_THROUGH|(present ? MOVEFILE_REPLACE_EXISTING : 0)))
            throw std::runtime_error("Cannot publish the library file. Check folder permissions.");
#else
        if (present) fs::rename(temp,path);
        else {
            // Publish without replacing a file that appeared during the write.
            fs::create_hard_link(temp,path);
            fs::remove(temp);
        }
#endif
    } catch (...) {
        std::error_code ignored;
        fs::remove(temp,ignored);
        throw;
    }
    return Save::written;
} catch (const fs::filesystem_error&) {
    throw std::runtime_error("Cannot save to the library folder. Check folder permissions.");
}

} // namespace orm::editor::library
