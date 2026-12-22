#pragma once

#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

struct sqlite3;

namespace lingualive {

struct KnowledgeDoc {
    std::string id;
    std::string category;
    std::string title;
    std::string content;
};

struct UtteranceRecord {
    std::string id;
    std::string session_id;
    std::string speaker;
    std::string source_lang;
    std::string target_lang;
    std::string original_text;
    std::string translated_text;
    std::string selected_reply;
    bool spoken_by_ai = false;
    int64_t timestamp_ms = 0;
};

struct VoiceProfileRecord {
    std::string id;
    std::string name;
    std::string ref_lang;
    std::string ref_transcript;
    std::string rvq_file_path;
    int64_t created_at_ms = 0;
};

/**
 * Local SQLite3 + FTS5 Store (Sections 16 & 17).
 * - Personal Knowledge & Glossary indexed via FTS5 (zero embedding model required).
 * - Conversation Memory (never saves raw audio by default; supports TXT/JSON/SRT export).
 * - Voice Profiles stored in an independent table so clearing conversation history never deletes voice profiles.
 */
class SqliteStore {
public:
    SqliteStore() = default;
    ~SqliteStore();

    SqliteStore(const SqliteStore&) = delete;
    SqliteStore& operator=(const SqliteStore&) = delete;

    bool open(const std::string& db_path, std::string* err = nullptr);
    void close();
    bool is_open() const noexcept;

    // Personal Knowledge (FTS5)
    bool upsert_knowledge(const KnowledgeDoc& doc, std::string* err = nullptr);
    std::vector<KnowledgeDoc> search_knowledge(const std::string& query, int32_t limit = 5);
    bool delete_knowledge(const std::string& doc_id, std::string* err = nullptr);

    // Conversation Sessions & Utterances
    bool create_session(const std::string& session_id,
                        const std::string& native_lang,
                        const std::string& partner_lang,
                        const std::string& mode,
                        const std::string& context_name);
    bool add_utterance(const UtteranceRecord& rec);
    std::string list_sessions_json(int32_t limit = 50);
    std::string export_session(const std::string& session_id, const std::string& format);
    bool delete_session(const std::string& session_id);
    bool clear_all_history();

    // Voice Profiles (independent of conversation history)
    bool save_voice_profile(const VoiceProfileRecord& rec);
    bool delete_voice_profile(const std::string& id, std::string* out_rvq_path = nullptr);
    bool get_voice_profile(const std::string& id, VoiceProfileRecord& out_rec);
    std::vector<VoiceProfileRecord> list_voice_profiles();

private:
    bool exec(const char* sql, std::string* err = nullptr);

    mutable std::mutex mu_;
    sqlite3* db_ = nullptr;
};

} // namespace lingualive
