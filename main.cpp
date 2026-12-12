#include <dpp/dpp.h>
#include <dpp/json.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <mutex>
#include <random>
#include <regex>
#include <shared_mutex>
#include <string>
#include <variant>
#include <vector>

using json = nlohmann::json;

// ============================================================================
//  Components V2 UI helpers (same look as the Node.js bot:
//  "### Title" + divider + body text inside a container, buttons below)
// ============================================================================
static constexpr std::uint32_t COLOR_SUCCESS = 0x57F287;
static constexpr std::uint32_t COLOR_DANGER = 0xED4245;
static constexpr std::uint32_t COLOR_WARNING = 0xFEE75C;

static const char* GIVEAWAY_EMOJI = "🎁";

static dpp::component text_display(const std::string& text) {
    dpp::component c;
    c.set_type(dpp::cot_text_display).set_content(text);
    return c;
}

static dpp::component divider() {
    dpp::component c;
    c.set_type(dpp::cot_separator).set_divider(true).set_spacing(dpp::sep_small);
    return c;
}

// panelContainer(title, desc)
static dpp::component panel_container(const std::string& title, const std::string& desc = "") {
    dpp::component c;
    c.set_type(dpp::cot_container);
    c.add_component_v2(text_display("### " + title));
    c.add_component_v2(divider());
    if (!desc.empty()) c.add_component_v2(text_display(desc));
    return c;
}

// statusReply(title, desc, color, ephemeral)
static dpp::message status_reply(const std::string& title, const std::string& desc,
                                 std::uint32_t color = COLOR_SUCCESS, bool ephemeral = false) {
    const char* icon = color == COLOR_DANGER ? "⚠️" : color == COLOR_WARNING ? "ℹ️" : "✅";
    dpp::component c;
    c.set_type(dpp::cot_container).set_accent(color);
    c.add_component_v2(text_display(std::string("### ") + icon + " " + title + "\n" + desc));

    dpp::message msg;
    msg.add_component(c);  // also sets the Components V2 flag
    if (ephemeral) msg.flags |= dpp::m_ephemeral;
    return msg;
}

static dpp::message no_permission_reply() {
    return status_reply("No permission", "You don’t have permission to use this command", COLOR_DANGER, true);
}

static bool has_perm(const dpp::slashcommand_t& event, dpp::permissions perm) {
    try {
        const dpp::permission& p = event.command.get_resolved_permission(event.command.usr.id);
        return p.can(dpp::p_administrator) || p.can(perm);
    } catch (...) {
        return false;
    }
}

// Returns true (and replies) when the command must stop
static bool deny_if_missing_perm(const dpp::slashcommand_t& event, dpp::permissions perm) {
    if (!event.command.guild_id) {
        event.reply(status_reply("Server only", "This command can only be used in a server", COLOR_DANGER, true));
        return true;
    }
    if (!has_perm(event, perm)) {
        event.reply(no_permission_reply());
        return true;
    }
    return false;
}

static std::string trim(const std::string& s) {
    std::size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) a++;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) b--;
    return s.substr(a, b - a);
}

// ============================================================================
//  Tiny JSON store (data/store.json) - panels and giveaways survive restarts
// ============================================================================
static std::mutex g_store_mutex;
static const char* STORE_DIR = "data";
static const char* STORE_PATH = "data/store.json";

static json load_store() {
    try {
        std::ifstream f(STORE_PATH);
        if (!f) return json::object();
        json j = json::parse(f);
        return j.is_object() ? j : json::object();
    } catch (...) {
        return json::object();
    }
}

static void save_store(const json& j) {
    std::filesystem::create_directories(STORE_DIR);
    std::ofstream f(STORE_PATH);
    f << j.dump(2);
}

// ============================================================================
//  /giveaway
// ============================================================================
static std::int64_t parse_duration_ms(const std::string& str) {
    static const std::regex re(R"(^\s*(\d+)\s*([smhdw])\s*$)", std::regex::icase);
    std::smatch m;
    if (!std::regex_match(str, m, re)) return 0;
    std::int64_t unit = 1;
    switch (std::tolower(static_cast<unsigned char>(m[2].str()[0]))) {
        case 's': unit = 1; break;
        case 'm': unit = 60; break;
        case 'h': unit = 3600; break;
        case 'd': unit = 86400; break;
        case 'w': unit = 604800; break;
    }
    return std::stoll(m[1].str()) * unit * 1000;
}

static std::vector<std::string> pick_winners(std::vector<std::string> entries, std::size_t count) {
    static thread_local std::mt19937 rng{std::random_device{}()};
    std::shuffle(entries.begin(), entries.end(), rng);
    if (entries.size() > count) entries.resize(count);
    return entries;
}

static std::string mention_list(const std::vector<std::string>& ids) {
    std::string out;
    for (const auto& id : ids) {
        if (!out.empty()) out += " ";
        out += "<@" + id + ">";
    }
    return out;
}

// buildGiveawayComponents(g)
static dpp::message build_giveaway_message(const json& g) {
    const bool ended = g.value("ended", false);
    const std::int64_t ts = g.value("endsAt", std::int64_t{0});
    const auto winner_ids = g.value("winnerIds", std::vector<std::string>{});
    const std::size_t entries = g.contains("entries") ? g["entries"].size() : 0;

    std::string lines =
        "**Prize:** " + g.value("prize", std::string("-")) + "\n" +
        "**Hosted by:** <@" + g.value("hostId", std::string("0")) + ">\n" +
        "**Winners:** " + std::to_string(g.value("winners", 1)) + "\n" +
        "**Entries:** " + std::to_string(entries);

    if (ended) {
        lines += winner_ids.empty() ? "\n**Winners:** no entries"
                                    : "\n**Winners:** " + mention_list(winner_ids);
    } else {
        lines += "\n**Ends:** <t:" + std::to_string(ts) + ":R> (<t:" + std::to_string(ts) + ":f>)";
    }

    dpp::component join;
    join.set_type(dpp::cot_button)
        .set_id("giveaway_join")
        .set_label(ended ? "Ended" : "Join")
        .set_emoji(GIVEAWAY_EMOJI)
        .set_style(ended ? dpp::cos_secondary : dpp::cos_success)
        .set_disabled(ended);
    dpp::component row;
    row.add_component(join);

    dpp::message msg;
    msg.add_component(panel_container(std::string(GIVEAWAY_EMOJI) + " " + (ended ? "Giveaway ended" : "Giveaway"), lines));
    msg.add_component(row);
    return msg;
}

// endGiveaway(guildId, messageId, { reroll })
static bool end_giveaway(dpp::cluster& bot, const std::string& message_id, bool reroll) {
    json g;
    {
        std::lock_guard<std::mutex> lock(g_store_mutex);
        json store = load_store();
        if (!store.contains("giveaways") || !store["giveaways"].contains(message_id)) return false;
        g = store["giveaways"][message_id];
        if (!reroll && g.value("ended", false)) return false;

        const auto entries = g.value("entries", std::vector<std::string>{});
        g["winnerIds"] = pick_winners(entries, static_cast<std::size_t>(g.value("winners", 1)));
        g["ended"] = true;
        store["giveaways"][message_id] = g;
        save_store(store);
    }

    const dpp::snowflake channel_id = std::stoull(g.value("channelId", std::string("0")));
    const std::string prize = g.value("prize", std::string("-"));
    const auto winner_ids = g.value("winnerIds", std::vector<std::string>{});

    // Update the giveaway message (button becomes "Ended")
    dpp::message edit = build_giveaway_message(g);
    edit.id = std::stoull(message_id);
    edit.channel_id = channel_id;
    bot.message_edit(edit);

    // Announce the winners as a reply
    const std::string text = winner_ids.empty()
        ? "No entries for giveaway **" + prize + "**"
        : "Congratulations " + mention_list(winner_ids) + " 🎉\nYou won **" + prize + "**";
    dpp::message announce;
    announce.channel_id = channel_id;
    announce.add_component(panel_container(std::string(GIVEAWAY_EMOJI) + " " + (reroll ? "Winners rerolled" : "Winners announced"), text));
    announce.set_reference(std::stoull(message_id));
    std::vector<dpp::snowflake> ping;
    for (const auto& id : winner_ids) ping.emplace_back(std::stoull(id));
    announce.set_allowed_mentions(false, false, false, false, ping, {});
    bot.message_create(announce);
    return true;
}

// checkGiveaways()
static void check_giveaways(dpp::cluster& bot) {
    std::vector<std::string> due;
    {
        std::lock_guard<std::mutex> lock(g_store_mutex);
        json store = load_store();
        if (!store.contains("giveaways")) return;
        const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
        for (auto it = store["giveaways"].begin(); it != store["giveaways"].end(); ++it) {
            if (!it.value().value("ended", false) && it.value().value("endsAt", std::int64_t{0}) <= now) {
                due.push_back(it.key());
            }
        }
    }
    for (const auto& id : due) end_giveaway(bot, id, false);
}

// Option helpers for sub-commands (/giveaway start|end|reroll)
static std::string opt_str(const dpp::command_data_option& sub, const std::string& name) {
    for (const auto& o : sub.options) {
        if (o.name == name && std::holds_alternative<std::string>(o.value)) return std::get<std::string>(o.value);
    }
    return "";
}
static std::int64_t opt_int(const dpp::command_data_option& sub, const std::string& name, std::int64_t def) {
    for (const auto& o : sub.options) {
        if (o.name == name && std::holds_alternative<std::int64_t>(o.value)) return std::get<std::int64_t>(o.value);
    }
    return def;
}
static dpp::snowflake opt_id(const dpp::command_data_option& sub, const std::string& name, dpp::snowflake def) {
    for (const auto& o : sub.options) {
        if (o.name == name && std::holds_alternative<dpp::snowflake>(o.value)) return std::get<dpp::snowflake>(o.value);
    }
    return def;
}

// ============================================================================
//  /panel  (title + image + lua code block, created or edited through a modal)
// ============================================================================
static std::mutex g_upload_mutex;
static std::map<std::string, std::string> g_panel_uploads;  // userId -> attachment URL

// buildPanelContainer({ title, image, code })
static dpp::message build_panel_message(dpp::snowflake channel_id, const std::string& title,
                                        const std::string& image, const std::string& code) {
    dpp::component item;
    item.set_type(dpp::cot_thumbnail).set_thumbnail(image);
    dpp::component gallery;
    gallery.set_type(dpp::cot_media_gallery).add_media_gallery_item(item);

    dpp::component c;
    c.set_type(dpp::cot_container);
    c.add_component_v2(text_display("### " + title));
    c.add_component_v2(divider());
    c.add_component_v2(gallery);
    c.add_component_v2(text_display("```lua\n" + code + "\n```"));

    dpp::message msg;
    msg.channel_id = channel_id;
    msg.add_component(c);
    return msg;
}

// panelInput(id, label, value, max, style)
static dpp::component panel_input(const std::string& id, const std::string& label, const std::string& value,
                                  std::uint32_t max_len, dpp::text_style_type style) {
    dpp::component c;
    c.set_type(dpp::cot_text).set_label(label).set_id(id).set_text_style(style).set_max_length(max_len).set_required(true);
    if (!value.empty()) c.set_default_value(dpp::utility::utf8substr(value, 0, max_len));
    return c;
}

static void collect_fields(const std::vector<dpp::component>& comps, std::map<std::string, std::string>& out) {
    for (const auto& c : comps) {
        if (!c.custom_id.empty() && std::holds_alternative<std::string>(c.value)) {
            out[c.custom_id] = std::get<std::string>(c.value);
        }
        collect_fields(c.components, out);
    }
}

static void save_panel_record(dpp::snowflake channel_id, dpp::snowflake message_id, const std::string& title,
                              const std::string& image, const std::string& code) {
    std::lock_guard<std::mutex> lock(g_store_mutex);
    json store = load_store();
    store["panels"][channel_id.str()] = {
        {"messageId", message_id.str()}, {"title", title}, {"image", image}, {"code", code}};
    save_store(store);
}

static void send_panel(dpp::cluster& bot, const dpp::form_submit_t& event, const std::string& edit_id,
                       const std::string& title, const std::string& image, const std::string& code) {
    const dpp::snowflake channel_id = event.command.channel_id;

    // Sends (or edits) the panel; `file_*` is set when the image is re-uploaded as an attachment
    auto publish = [&bot, event, channel_id, edit_id, title, image, code](
                       const std::string& image_ref, const std::string& file_name,
                       const std::string& file_body, const std::string& mime) {
        dpp::message msg = build_panel_message(channel_id, title, image_ref, code);
        if (!file_body.empty()) msg.add_file(file_name, file_body, mime);

        auto done = [event, channel_id, title, image, code](const dpp::confirmation_callback_t& cb) {
            if (cb.is_error()) {
                event.edit_original_response(dpp::message(
                    "Couldn't post the panel. Check my permissions in this channel and that the image link works."));
                return;
            }
            const dpp::message posted = std::get<dpp::message>(cb.value);
            save_panel_record(channel_id, posted.id, title, image, code);
            event.edit_original_response(dpp::message("Done ✅"));
        };

        if (edit_id == "new") {
            bot.message_create(msg, done);
        } else {
            msg.id = std::stoull(edit_id);
            bot.message_edit(msg, done);
        }
    };

    // Discord CDN links expire, so re-upload those as an attachment (same as the Node.js bot)
    std::smatch host_match;
    std::string host;
    static const std::regex host_re(R"(^https?://([^/?#]+))");
    if (std::regex_search(image, host_match, host_re)) {
        host = host_match[1].str();
        std::transform(host.begin(), host.end(), host.begin(), [](unsigned char ch) { return std::tolower(ch); });
    }

    if (host == "cdn.discordapp.com" || host == "media.discordapp.net") {
        static const std::regex ext_re(R"(\.(png|jpe?g|gif|webp)(?:$|\?))", std::regex::icase);
        std::smatch ext_match;
        std::string ext = ".png";
        if (std::regex_search(image, ext_match, ext_re)) {
            ext = "." + ext_match[1].str();
            std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char ch) { return std::tolower(ch); });
        }
        std::string mime = "image/png";
        if (ext == ".jpg" || ext == ".jpeg") mime = "image/jpeg";
        else if (ext == ".gif") mime = "image/gif";
        else if (ext == ".webp") mime = "image/webp";
        const std::string name = "panel" + ext;

        bot.request(image, dpp::m_get, [event, publish, name, mime](const dpp::http_request_completion_t& r) {
            if (r.status != 200 || r.body.empty()) {
                event.edit_original_response(dpp::message("Couldn't download that image. Try again or use another link."));
                return;
            }
            publish("attachment://" + name, name, r.body, mime);
        });
    } else {
        publish(image, "", "", "");
    }
}

// ============================================================================
//  Rock Paper Scissors game data
// ============================================================================
// These are Application Emojis uploaded in this bot's Developer Portal
struct Choice {
    const char* key;
    const char* name;
    const char* emoji_name;
    std::uint64_t emoji_id;
};

static const Choice CHOICES[3] = {
    {"rock",    "Rock",     "emoji_rock",    1581153788809445376ULL},
    {"paper",   "Paper",    "emoji_paper",   1581153791451856949ULL},
    {"scissor", "Scissors", "emoji_scissor", 1581153793930690651ULL},
};
static const std::uint64_t LOADING_EMOJI_ID = 1581153785366053004ULL;

static std::string emoji_tag(const char* name, std::uint64_t id) {
    return "<:" + std::string(name) + ":" + std::to_string(id) + ">";
}

static std::string choice_tag(int i) {
    return emoji_tag(CHOICES[i].emoji_name, CHOICES[i].emoji_id);
}

// Choice buttons (custom_id = rps_<choice>_<userId>)
static dpp::message make_menu(const std::string& owner, const std::string& text, bool disabled = false) {
    dpp::message msg(text);
    dpp::component row;
    for (int i = 0; i < 3; i++) {
        row.add_component(
            dpp::component()
                .set_type(dpp::cot_button)
                .set_style(dpp::cos_secondary)
                .set_label(CHOICES[i].name)
                .set_emoji(CHOICES[i].emoji_name, CHOICES[i].emoji_id)
                .set_id(std::string("rps_") + CHOICES[i].key + "_" + owner)
                .set_disabled(disabled));
    }
    msg.add_component(row);
    return msg;
}

static int choice_index(const std::string& key) {
    for (int i = 0; i < 3; i++) {
        if (key == CHOICES[i].key) return i;
    }
    return -1;
}

// ============================================================================
//  main
// ============================================================================
int main() {
    // Read the token from an environment variable (never hardcode it)
    const char* token = std::getenv("DISCORD_TOKEN");
    if (!token || std::string(token).empty()) {
        std::cerr << "DISCORD_TOKEN not found - set the environment variable before running the bot\n";
        return 1;
    }

    // Only the Guilds intent, same as the Node.js version
    dpp::cluster bot(token, dpp::i_guilds);
    bot.on_log(dpp::utility::cout_logger());

    // ---------- Slash commands ----------
    bot.on_slashcommand([&bot](const dpp::slashcommand_t& event) {
        const std::string name = event.command.get_command_name();

        if (name == "ping") {
            event.reply("Pong! 🏓 " + std::to_string(static_cast<int>(bot.rest_ping * 1000)) + " ms");

        } else if (name == "hello") {
            event.reply("Hello <@" + event.command.usr.id.str() + "> 👋");

        } else if (name == "say") {
            std::string text = std::get<std::string>(event.get_parameter("text"));
            dpp::message msg(text);
            msg.set_allowed_mentions(false, false, false, false, {}, {});  // block @everyone / @here
            event.reply(msg);

        } else if (name == "avatar") {
            dpp::snowflake uid = event.command.usr.id;
            auto param = event.get_parameter("user");
            if (std::holds_alternative<dpp::snowflake>(param)) {
                uid = std::get<dpp::snowflake>(param);
            }
            const dpp::user& u = event.command.get_resolved_user(uid);
            dpp::embed embed = dpp::embed()
                .set_color(0x5865F2)
                .set_title(u.username + "'s avatar")
                .set_image(u.get_avatar_url(1024));
            event.reply(dpp::message(event.command.channel_id, embed));

        } else if (name == "rps") {
            const std::string owner = event.command.usr.id.str();
            event.reply(make_menu(owner, "<@" + owner + "> Make your choice! Rock, Paper or Scissors?"));

        } else if (name == "panel") {
            if (deny_if_missing_perm(event, dpp::p_administrator)) return;

            const std::string channel_key = event.command.channel_id.str();
            const std::string user_key = event.command.usr.id.str();

            // Reuse the last panel in this channel unless "new" is true
            bool want_new = false;
            auto new_param = event.get_parameter("new");
            if (std::holds_alternative<bool>(new_param)) want_new = std::get<bool>(new_param);

            std::string edit_id = "new";
            std::string cur_title, cur_image, cur_code;
            if (!want_new) {
                std::lock_guard<std::mutex> lock(g_store_mutex);
                json store = load_store();
                if (store.contains("panels") && store["panels"].contains(channel_key)) {
                    const json& p = store["panels"][channel_key];
                    edit_id = p.value("messageId", std::string("new"));
                    cur_title = p.value("title", std::string());
                    cur_image = p.value("image", std::string());
                    cur_code = p.value("code", std::string());
                }
            }

            // Optional image/GIF uploaded straight from the device
            bool has_file = false;
            auto file_param = event.get_parameter("file");
            if (std::holds_alternative<dpp::snowflake>(file_param)) {
                const dpp::attachment& att = event.command.get_resolved_attachment(std::get<dpp::snowflake>(file_param));
                if (att.content_type.rfind("image/", 0) != 0) {
                    event.reply(status_reply("Invalid file", "Please attach an image or GIF only", COLOR_DANGER, true));
                    return;
                }
                std::lock_guard<std::mutex> lock(g_upload_mutex);
                g_panel_uploads[user_key] = att.url;
                has_file = true;
            } else {
                std::lock_guard<std::mutex> lock(g_upload_mutex);
                g_panel_uploads.erase(user_key);
            }

            dpp::interaction_modal_response modal("panel:" + edit_id, edit_id == "new" ? "Create panel" : "Edit panel");
            modal.add_component(panel_input("title", "Title", cur_title, 200, dpp::text_short));
            modal.add_row();
            if (!has_file) {
                modal.add_component(panel_input("image", "Image/GIF URL (https://...)", cur_image, 1000, dpp::text_short));
                modal.add_row();
            }
            modal.add_component(panel_input("code", "Code block text", cur_code, 1800, dpp::text_paragraph));
            event.dialog(modal);

        } else if (name == "giveaway") {
            if (deny_if_missing_perm(event, dpp::p_manage_guild)) return;

            const dpp::command_interaction ci = event.command.get_command_interaction();
            if (ci.options.empty()) return;
            const dpp::command_data_option& sub = ci.options[0];

            // ----- /giveaway start -----
            if (sub.name == "start") {
                const std::string prize = trim(opt_str(sub, "prize"));
                const std::int64_t ms = parse_duration_ms(opt_str(sub, "duration"));
                const std::int64_t winners = opt_int(sub, "winners", 1);
                const dpp::snowflake channel = opt_id(sub, "channel", event.command.channel_id);

                if (ms == 0) {
                    event.reply(status_reply("Invalid format", "Use a format such as `30m`, `2h`, `1d`, `1w`", COLOR_DANGER, true));
                    return;
                }
                if (ms < 10000 || ms > 30LL * 86400 * 1000) {
                    event.reply(status_reply("Invalid format", "Duration must be between 10 seconds and 30 days", COLOR_DANGER, true));
                    return;
                }

                json g = {
                    {"channelId", channel.str()},
                    {"prize", prize},
                    {"hostId", event.command.usr.id.str()},
                    {"winners", winners},
                    {"endsAt", static_cast<std::int64_t>(std::time(nullptr)) + ms / 1000},
                    {"entries", json::array()},
                    {"ended", false},
                    {"winnerIds", json::array()},
                };

                // Private "thinking" reply first, then post the giveaway and edit the reply
                event.thinking(true, [&bot, event, g, channel](const dpp::confirmation_callback_t&) {
                    dpp::message msg = build_giveaway_message(g);
                    msg.channel_id = channel;
                    msg.set_allowed_mentions(false, false, false, false, {}, {});

                    bot.message_create(msg, [event, g, channel](const dpp::confirmation_callback_t& cb) {
                        if (cb.is_error()) {
                            event.edit_original_response(status_reply(
                                "Error", "The bot can’t send messages there. Please check permissions", COLOR_DANGER, true));
                            return;
                        }
                        const dpp::message posted = std::get<dpp::message>(cb.value);
                        {
                            std::lock_guard<std::mutex> lock(g_store_mutex);
                            json store = load_store();
                            store["giveaways"][posted.id.str()] = g;
                            save_store(store);
                        }
                        event.edit_original_response(status_reply(
                            "Giveaway started",
                            "Sent to <#" + channel.str() + ">\nMessage ID: `" + posted.id.str() + "`",
                            COLOR_SUCCESS, true));
                    });
                });
                return;
            }

            // ----- /giveaway end | reroll -----
            const std::string message_id = trim(opt_str(sub, "message_id"));
            json g;
            bool found = false;
            if (std::regex_match(message_id, std::regex(R"(^\d+$)"))) {
                std::lock_guard<std::mutex> lock(g_store_mutex);
                json store = load_store();
                if (store.contains("giveaways") && store["giveaways"].contains(message_id)) {
                    g = store["giveaways"][message_id];
                    found = true;
                }
            }
            if (!found) {
                event.reply(status_reply("Giveaway not found", "Check the message ID again", COLOR_DANGER, true));
                return;
            }

            const bool ended = g.value("ended", false);
            if (sub.name == "end") {
                if (ended) {
                    event.reply(status_reply("Already ended", "This giveaway has ended. Use `/giveaway reroll` to pick again", COLOR_WARNING, true));
                    return;
                }
                event.thinking(true, [&bot, event, message_id](const dpp::confirmation_callback_t&) {
                    end_giveaway(bot, message_id, false);
                    event.edit_original_response(status_reply("Giveaway ended", "Winners announced", COLOR_SUCCESS, true));
                });

            } else if (sub.name == "reroll") {
                if (!ended) {
                    event.reply(status_reply("Not ended yet", "This giveaway is still running. Use `/giveaway end` first", COLOR_WARNING, true));
                    return;
                }
                event.thinking(true, [&bot, event, message_id](const dpp::confirmation_callback_t&) {
                    end_giveaway(bot, message_id, true);
                    event.edit_original_response(status_reply("Rerolled", "New winners announced", COLOR_SUCCESS, true));
                });
            }
        }
    });

    // ---------- Panel modal submit ----------
    bot.on_form_submit([&bot](const dpp::form_submit_t& event) {
        const std::string cid = event.custom_id;
        if (cid.rfind("panel:", 0) != 0) return;
        const std::string edit_id = cid.substr(6);

        std::map<std::string, std::string> fields;
        collect_fields(event.components, fields);

        const std::string title = trim(fields["title"]);
        const std::string code = trim(fields["code"]);
        std::string image;
        if (fields.count("image")) {
            image = trim(fields["image"]);
        } else {
            std::lock_guard<std::mutex> lock(g_upload_mutex);
            auto it = g_panel_uploads.find(event.command.usr.id.str());
            if (it != g_panel_uploads.end()) image = it->second;
        }

        static const std::regex url_re(R"(^https?://\S+$)");
        if (!std::regex_match(image, url_re)) {
            event.reply(dpp::message("Use an http(s) image URL, or run /panel again and attach a file")
                            .set_flags(dpp::m_ephemeral));
            return;
        }

        // deferReply({ ephemeral }), then post once Discord has accepted the deferral
        event.thinking(true, [&bot, event, edit_id, title, image, code](const dpp::confirmation_callback_t&) {
            send_panel(bot, event, edit_id, title, image, code);
        });
    });

    // ---------- Buttons ----------
    bot.on_button_click([&bot](const dpp::button_click_t& event) {
        const std::string id = event.custom_id;

        // ----- Giveaway join / leave -----
        if (id == "giveaway_join") {
            const dpp::snowflake mid = event.command.msg.id ? event.command.msg.id : event.command.message_id;
            const std::string key = mid.str();

            json g;
            bool joined = false;
            {
                std::lock_guard<std::mutex> lock(g_store_mutex);
                json store = load_store();
                if (!store.contains("giveaways") || !store["giveaways"].contains(key)) {
                    event.reply(dpp::message("Data for this giveaway was not found").set_flags(dpp::m_ephemeral));
                    return;
                }
                g = store["giveaways"][key];
                const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
                if (g.value("ended", false) || g.value("endsAt", std::int64_t{0}) <= now) {
                    event.reply(dpp::message("This giveaway has ended").set_flags(dpp::m_ephemeral));
                    return;
                }

                auto entries = g.value("entries", std::vector<std::string>{});
                const std::string user = event.command.usr.id.str();
                auto it = std::find(entries.begin(), entries.end(), user);
                joined = (it != entries.end());
                if (joined) entries.erase(it);
                else entries.push_back(user);
                g["entries"] = entries;

                store["giveaways"][key] = g;
                save_store(store);
            }

            event.reply(dpp::ir_update_message, build_giveaway_message(g),
                        [event, joined](const dpp::confirmation_callback_t&) {
                            event.follow_up(
                                dpp::message(joined ? "You left the giveaway"
                                                    : "You joined the giveaway ✅ Press the button again to leave")
                                    .set_flags(dpp::m_ephemeral));
                        });
            return;
        }

        // ----- Rock Paper Scissors buttons: rps_<action>_<ownerId> -----
        if (id.rfind("rps_", 0) != 0) return;

        const std::size_t sep = id.find('_', 4);
        if (sep == std::string::npos) return;
        const std::string action = id.substr(4, sep - 4);
        const std::string owner = id.substr(sep + 1);

        // Only the player who started the game can press the buttons
        if (owner != event.command.usr.id.str()) {
            event.reply(dpp::message("This isn't your game. Use /rps to start your own.")
                            .set_flags(dpp::m_ephemeral));
            return;
        }

        // Play again
        if (action == "again") {
            event.reply(dpp::ir_update_message,
                        make_menu(owner, "<@" + owner + "> Make your choice! Rock, Paper or Scissors?"));
            return;
        }

        const int player = choice_index(action);
        if (player < 0) return;

        // Bot picks randomly
        static thread_local std::mt19937 rng{std::random_device{}()};
        const int botPick = std::uniform_int_distribution<int>(0, 2)(rng);

        // Show loading first (buttons disabled)
        const std::string loadingText =
            "<@" + owner + "> picked " + choice_tag(player) + " **" + CHOICES[player].name + "**\n"
            "The bot is thinking... " + emoji_tag("loading", LOADING_EMOJI_ID);
        event.reply(dpp::ir_update_message, make_menu(owner, loadingText, true));

        // Wait 2 seconds, then reveal the result
        bot.start_timer([&bot, event, owner, player, botPick](dpp::timer t) {
            bot.stop_timer(t);

            const int diff = (player - botPick + 3) % 3;  // 0 draw, 1 win, 2 lose
            std::string result;
            if (diff == 0)      result = "🤝 **It's a draw!**";
            else if (diff == 1) result = "🎉 **You win!**";
            else                result = "💀 **You lose!**";

            const std::string text =
                "<@" + owner + ">  " + choice_tag(player) + "  **VS**  " + choice_tag(botPick) + "  Bot\n"
                "You played **" + CHOICES[player].name + "** / Bot played **" + CHOICES[botPick].name + "**\n" +
                result;

            dpp::message msg(text);
            msg.add_component(
                dpp::component().add_component(
                    dpp::component()
                        .set_type(dpp::cot_button)
                        .set_style(dpp::cos_primary)
                        .set_label("Play again")
                        .set_emoji("🔁")
                        .set_id("rps_again_" + owner)));
            event.edit_original_response(msg);
        }, 2);
    });

    // ---------- Register commands when the bot is ready ----------
    bot.on_ready([&bot](const dpp::ready_t&) {
        std::cout << "[BOT] Online: " << bot.me.format_username() << std::endl;

        if (dpp::run_once<struct register_bot_commands>()) {
            bot.global_bulk_command_create({
                dpp::slashcommand("ping", "Check the bot's latency", bot.me.id),
                dpp::slashcommand("hello", "Make the bot say hello", bot.me.id),
                dpp::slashcommand("say", "Make the bot say something", bot.me.id)
                    .add_option(dpp::command_option(dpp::co_string, "text", "What the bot should say", true)),
                dpp::slashcommand("avatar", "Show a user's avatar", bot.me.id)
                    .add_option(dpp::command_option(dpp::co_user, "user", "User to look up (default: yourself)", false)),
                dpp::slashcommand("rps", "Play Rock Paper Scissors against the bot", bot.me.id),

                dpp::slashcommand("panel", "Create or edit a panel (image + code block) here", bot.me.id)
                    .add_option(dpp::command_option(dpp::co_attachment, "file", "Image/GIF from your device", false))
                    .add_option(dpp::command_option(dpp::co_boolean, "new", "Send a new panel instead of editing the last one", false))
                    .set_default_permissions(dpp::p_administrator),

                dpp::slashcommand("giveaway", "Manage giveaways", bot.me.id)
                    .add_option(dpp::command_option(dpp::co_sub_command, "start", "Start a new giveaway")
                        .add_option(dpp::command_option(dpp::co_string, "prize", "Prize", true).set_max_length(std::int64_t{200}))
                        .add_option(dpp::command_option(dpp::co_string, "duration", "Duration, e.g. 30m, 2h, 1d, 1w", true))
                        .add_option(dpp::command_option(dpp::co_integer, "winners", "Number of winners (default 1)", false)
                                        .set_min_value(std::int64_t{1}).set_max_value(std::int64_t{20}))
                        .add_option(dpp::command_option(dpp::co_channel, "channel", "Giveaway channel (defaults to this one)", false)
                                        .add_channel_type(dpp::CHANNEL_TEXT)))
                    .add_option(dpp::command_option(dpp::co_sub_command, "end", "End a giveaway now")
                        .add_option(dpp::command_option(dpp::co_string, "message_id", "Giveaway message ID", true)))
                    .add_option(dpp::command_option(dpp::co_sub_command, "reroll", "Reroll winners of an ended giveaway")
                        .add_option(dpp::command_option(dpp::co_string, "message_id", "Giveaway message ID", true)))
                    .set_default_permissions(dpp::p_manage_guild),
            });

            // Status: "Watching [ 🌎 Servers: N | 🥳 User: N ]" + quote line, refreshed every 60s
            auto update_status = [&bot]() {
                std::uint64_t servers = 0;
                std::uint64_t users = 0;
                {
                    auto* cache = dpp::get_guild_cache();
                    std::shared_lock lock(cache->get_mutex());
                    for (auto& entry : cache->get_container()) {
                        servers++;
                        users += entry.second->member_count;
                    }
                }
                const std::string line1 = "[ 🌎 Servers: " + std::to_string(servers) +
                                          " | 🥳 User: " + std::to_string(users) + " ]";
                const std::string line2 = "Defeat is the teacher that moves us forward";
                bot.set_presence(dpp::presence(
                    dpp::ps_online,
                    dpp::activity(dpp::at_watching, line1, line2, "")));
            };
            update_status();
            bot.start_timer([update_status](dpp::timer) { update_status(); }, 60);

            // Auto-end giveaways when their time is up (checked every 15s)
            bot.start_timer([&bot](dpp::timer) { check_giveaways(bot); }, 15);
        }
    });

    bot.start(dpp::st_wait);
    return 0;
}
