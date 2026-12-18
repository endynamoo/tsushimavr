#pragma once

// Inventory v2 (docs/INVENTORY-3D.md): one indexed mesh (game/ItemModelIndex.h) read from the player's
// install into a model (game/ItemModel.h): its .xmesh from gapack_meshes.psarc by the entry's name hash,
// each submesh's record from the gapack_misc_<x>.psarc the index names, the detail class within the
// budget. No Windows code: the archives' bytes come through `open` (ItemModelGame.cpp's files, or the
// self-test's `--install` run), so item_model_selftest can read a real install too.

#include <cstdint>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "game/ClassBank.h"
#include "game/ItemModel.h"
#include "game/ItemModelIndex.h"

namespace tsv::itemmodel {

// The DSAR archives by file name ("gapack_meshes.psarc"), opened once each.
class Archives {
public:
    // `open(name)`: the file's raw reader, or null when it is not there.
    using Opener = std::function<classbank::FileRead(const std::string& name)>;
    explicit Archives(Opener open) : open_(std::move(open)) {}

    // The archive's DSAR, or null (`why`) when it cannot be read.
    classbank::Dsar* Get(const std::string& name, const char** why) {
        auto it = kept_.find(name);
        if (it == kept_.end()) {
            auto k = std::make_unique<Kept>();
            classbank::FileRead read = open_ ? open_(name) : classbank::FileRead();
            if (!read) {
                k->why = "the archive is not readable";
            } else {
                k->ok = k->dsar.Open(read, &k->why);
            }
            it = kept_.emplace(name, std::move(k)).first;
        }
        if (!it->second->ok) {
            *why = it->second->why;
            return nullptr;
        }
        return &it->second->dsar;
    }

private:
    struct Kept {
        classbank::Dsar dsar;
        bool ok = false;
        const char* why = "";
    };
    Opener open_;
    std::map<std::string, std::unique_ptr<Kept>> kept_;
};

struct Loaded {
    int cls = -1;        // the detail class drawn
    int parts = 0;       // its submeshes
    int records = 0;     // submeshes whose record was found and checked
    int refused = 0;     // records found but refused (ParseRecord)
    const char* refusedWhy = "";
};

// Reads index mesh `m` into `model`. False (with `why`) on anything unexpected; nothing is half-made
// into a model the caller keeps (it is the caller's to drop on false). `most`: the detail class's
// triangle budget (ChooseClass; the menu's kMostTriangles by default). `partEnds` (null: not wanted):
// the model's index count after each part, in order (the dead samurai colours each part:
// game/DeadSamurai.h).
inline bool LoadIndexed(const index::Mesh& m, Archives* archives, Model* model, Loaded* info, const char** why,
                        int most = kMostTriangles, std::vector<uint32_t>* partEnds = nullptr) {
    classbank::Dsar* meshes = archives->Get("gapack_meshes.psarc", why);
    if (!meshes) return false;
    auto out = [meshes](uint64_t off, uint8_t* dst, size_t n) { return meshes->Read(off, dst, n); };
    classbank::Entry e;
    if (!classbank::FindEntry(out, m.md5, &e, why)) {
        if (std::strstr(*why, "legends_mode")) *why = "the mesh is not in gapack_meshes.psarc (the install changed?)";
        return false;
    }
    if (e.size != m.size) return (*why = "the mesh's size is not the index's (the install changed?)", false);
    std::vector<uint8_t> x(static_cast<size_t>(e.size));
    if (!meshes->Read(e.offset, x.data(), x.size())) return (*why = "the mesh's bytes are not readable", false);
    uint64_t buffers = 0;
    std::vector<Sub> subs;
    if (!ParseXmesh(x.data(), x.size(), &buffers, &subs, why)) return false;
    std::vector<Record> records(subs.size());
    std::vector<bool> have(subs.size(), false);
    std::vector<ClassTris> sizes;
    for (size_t s = 0; s < subs.size(); ++s) {
        const index::Record* r = nullptr;
        for (int k = m.firstRecord; k < m.firstRecord + m.records && k < index::kRecordCount; ++k) {
            if (index::kRecords[k].hash == subs[s].hash) r = &index::kRecords[k];
        }
        if (!r || r->at < kRecordBefore) continue;
        const char* awhy = "";
        classbank::Dsar* a = archives->Get(std::string("gapack_misc_") + r->archive + ".psarc", &awhy);
        if (!a) continue;
        uint8_t bytes[kRecordBytes];
        if (!a->Read(r->at - kRecordBefore, bytes, sizeof(bytes))) continue;
        const char* rwhy = "";
        if (!ParseRecord(bytes, sizeof(bytes), subs[s].hash, subs[s].streams, &records[s], &rwhy)) {
            ++info->refused;
            info->refusedWhy = rwhy;
            continue;
        }
        have[s] = true;
        ++info->records;
        sizes.push_back({subs[s].Class(), static_cast<int>(records[s].indices / 3)});
    }
    info->cls = ChooseClass(sizes, most);
    if (info->cls < 0) {
        return (*why = info->refused ? "every record found was refused (the install changed?)"
                                     : "no submesh's record was found",
                false);
    }
    info->parts = 0;
    for (size_t s = 0; s < subs.size(); ++s) {
        if (!have[s] || subs[s].Class() != info->cls) continue;
        if (!AddSub(x.data(), x.size(), buffers, subs[s], records[s], model, why)) return false;
        ++info->parts;
        if (partEnds) partEnds->push_back(static_cast<uint32_t>(model->index.size()));
    }
    if (model->Empty()) return (*why = "the chosen detail has no triangles", false);
    return true;
}

}  // namespace tsv::itemmodel
