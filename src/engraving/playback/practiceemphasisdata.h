/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2026 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#pragma once

#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "global/async/channel.h"
#include "global/types/bytearray.h"
#include "global/types/translatablestring.h"

namespace mu::engraving {
class Chord;
class EngravingItem;
class Measure;
class Note;
class Score;

//! Practice-track emphasis stored beside the score, never in notation properties.
//!
//! Each part is a rule (builtin SATB, or an optional parent) plus its own added and
//! removed notes. Membership is parent-or-rule notes, plus additions, minus removals.
//! Checking a part only decides whether its members are loud. Loudness is the union of
//! the checked parts. A single notehead is claimed by both builtin parts of that voice
//! (written unison). The top note of a chord belongs to the "1" part and every lower
//! notehead belongs to the "2" part.
class PracticeEmphasisData
{
public:
    static constexpr float DEFAULT_EMPHASIZED_DB = 9.f;
    static constexpr float DEFAULT_OTHER_DB = -15.f;
    static constexpr float SOLO_MUTE_DB = -60.f;
    static constexpr int CURRENT_VERSION = 4;
    static constexpr int MAX_CHORD_POSITION = 8;

    enum class Role {
        Any,
        Top,
        Lower,
        // Closed TTBB: the whole voice when the staff has 2+ sounding voices,
        // otherwise the top or lower noteheads of a one-voice chord.
        StaffTop,
        StaffLower
    };

    enum class ChoirLayout {
        None,
        OneStaff,
        ClosedSatb,
        ClosedTtbb,
        Open
    };

    // EditedAdded uses the same note color as Edited. NotationPainting draws a
    // screen-only highlighter behind those noteheads while the Editing tab is open.
    enum class Highlight {
        None,
        Edited,
        EditedAdded,
        OtherLoud
    };

    enum class MembershipOp {
        Add,
        Subtract,
        Replace
    };

    struct PartRule {
        std::string id;
        std::string name;
        std::string staffEid;
        int staffIndex = 0;
        int voice = 0;
        Role role = Role::Top;
        bool selected = false;
        bool builtin = false;
        std::string parentId;
        std::vector<std::string> added;
        std::vector<std::string> removed;

        bool operator==(const PartRule& other) const;
    };

    struct Document {
        int version = CURRENT_VERSION;
        bool playbackActive = false;
        bool emphasisMode = false;
        float emphasizedDb = DEFAULT_EMPHASIZED_DB;
        float otherDb = DEFAULT_OTHER_DB;
        int fromMeasure = 0;
        int toMeasure = 0;
        std::string editingPartId;
        bool solo = false;
        bool onlyAttenuateEmphasizedMeasures = false;
        std::vector<PartRule> parts;

        bool operator==(const Document& other) const;
    };

    static std::vector<PartRule> templatesForStaffCount(int staffCount);
    static ChoirLayout choirLayout(const Score* score);
    static std::vector<PartRule> templatesForScore(const Score* score);

    //! Paint later (higher rank) so emphasized unison noteheads are not covered
    //! by an unemphasized note on a later voice. Falls back to elementLessThan.
    static int highlightPaintRank(const EngravingItem* item);
    static bool paintItemsLessThan(const EngravingItem* a, const EngravingItem* b);

    const Document& document() const { return m_document; }
    void setDocument(Document document, bool notifyListeners = true);
    void applyUndoableSnapshot(Document snapshot);

    bool isDefault() const;
    muse::ByteArray toJson() const;
    bool fromJson(const muse::ByteArray& json);

    void setPlaybackActive(bool active);
    void setEmphasisMode(bool enabled);
    void setGains(float emphasizedDb, float otherDb);
    void setRange(int fromMeasure, int toMeasure);
    void setPartSelected(const Score* score, const std::string& id, bool selected);
    void setEditingPartId(const Score* score, const std::string& id);
    void setSolo(bool enabled);
    void setOnlyAttenuateEmphasizedMeasures(bool enabled);
    void setPartName(const std::string& id, const std::string& name);
    void setPartParent(const Score* score, const std::string& id, const std::string& parentId);
    std::string addCustomPart(const Score* score, const std::string& name = {}, const std::string& parentId = {});
    bool deletePart(const std::string& id);
    void resetPartEdits(const Score* score, const std::string& id);
    bool copyFromPart(const Score* score, const std::string& targetId, const std::string& sourceId,
                      MembershipOp op = MembershipOp::Replace);
    bool assignNotes(const Score* score, const std::string& partId, const std::vector<Note*>& notes, bool assign);
    bool applyStaffChordPosition(const Score* score, const std::string& targetId, int staffIndex, int positionFromHighest,
                                 MembershipOp op = MembershipOp::Add);

    //! Chord::notes() is lowest-to-highest. Position 1 is the highest pitch;
    //! equal pitches keep Chord::notes() order so unison position 1 is notes.front().
    static std::vector<Note*> notesHighestToLowest(const Chord* chord);
    static bool noteMatchesChordPosition(const Note* note, int positionFromHighest);

    //! Parent dropdown values: empty string first ("(none)"), then every visible part
    //! that would not create a parent cycle. Index 0 is always none.
    std::vector<std::string> parentOptionIds(const Score* score, const std::string& childId) const;
    int parentOptionIndex(const Score* score, const std::string& childId, const std::string& parentId) const;

    bool partSelected(const std::string& id) const;
    bool partContains(const Note* note, const std::string& partId) const;
    bool isEmphasized(const Note* note) const;
    Highlight noteHighlight(const Note* note) const;
    bool playbackEngaged() const;
    float otherGainDb() const;
    void setEditingHighlights(bool enabled);
    bool editingHighlights() const { return m_editingHighlights; }

    //! True when playback mixing should run for this note. Empty measures are
    //! skipped when onlyAttenuateEmphasizedMeasures is on (O(log n) lookup).
    bool appliesPlaybackMixing(const Note* note) const;

    //! Displayed measure numbers that contain at least one emphasized note.
    //! Rebuilt in the same score walk as emphasizedVoices().
    bool measureContainsEmphasizedNote(const Measure* measure) const;

    //! Staff/voice pairs that contain at least one emphasized note.
    std::vector<std::pair<int, int> > emphasizedVoices(const Score* score) const;

    //! Sorted [startTick, endTick) ranges for measures that contain emphasis.
    const std::vector<std::pair<int, int> >& emphasizedMeasureTickRanges(const Score* score) const;

    muse::async::Channel<> changed() const { return m_changed; }
    muse::async::Channel<> nonUndoableChanged() const { return m_nonUndoableChanged; }
    muse::async::Channel<> highlightsChanged() const { return m_highlightsChanged; }

private:
    const PartRule* findPart(const std::string& id) const;
    PartRule* findPart(const std::string& id);
    PartRule* ensurePart(const Score* score, const std::string& id);
    std::vector<PartRule> visibleParts(const Score* score) const;
    const PartRule* resolvePart(const Score* score, const std::string& id) const;

    PartRule alignedBuiltin(const Score* score, const PartRule& part) const;
    bool ruleMatches(const Note* note, const PartRule& part) const;
    bool baseContains(const PartRule& part, const Note* note, std::unordered_set<std::string>& visiting) const;
    bool partContains(const PartRule& part, const Note* note, std::unordered_set<std::string>& visiting) const;
    bool isInCheckedUnion(const Note* note) const;
    bool noteManuallyAdded(const Note* note, const std::string& partId) const;
    int resolvedStaffIndex(const Score* score, const PartRule& part) const;
    bool wouldCreateCycle(const std::string& childId, const std::string& parentId) const;
    void bindStaffEid(const Score* score, PartRule& part) const;
    void setMembership(PartRule& part, Note* note, bool assign);
    void applyMembershipOp(const Score* score, PartRule& target, const std::unordered_set<std::string>& sourceEids, MembershipOp op);
    std::unordered_set<std::string> collectPartNoteEids(const Score* score, const std::string& partId) const;
    void applyNonUndoableChange();
    void commitToScoreUndo(const Score* score, const Document& before, const muse::TranslatableString& actionName);
    void projectNonUndoableFields(Document& snap) const;
    void notifyListeners(bool nonUndoable = false);
    void invalidatePlaybackCache() const;
    void rebuildPlaybackCache(const Score* score) const;
    void ensurePlaybackCache(const Score* score) const;

    Document m_document;
    muse::ByteArray m_unreadableSidecar;
    bool m_editingHighlights = false;
    muse::async::Channel<> m_changed;
    muse::async::Channel<> m_nonUndoableChanged;
    muse::async::Channel<> m_highlightsChanged;

    mutable bool m_playbackCacheValid = false;
    mutable const Score* m_playbackCacheScore = nullptr;
    mutable std::vector<int> m_emphasizedMeasureNumbers;
    mutable std::vector<std::pair<int, int> > m_emphasizedMeasureTickRanges;
    mutable std::vector<std::pair<int, int> > m_emphasizedVoices;
};
}
