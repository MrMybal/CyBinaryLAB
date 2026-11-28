#include <cybinarylab/rules.hpp>

#include "detail.hpp"

#include <cctype>
#include <charconv>
#include <functional>
#include <optional>

namespace cybinarylab {
namespace {

using namespace detail;

constexpr std::size_t max_pattern_span = 4096;

[[noreturn]] void fail(int line, const std::string& message) {
    throw Error(ErrorCode::invalid_format, "Rule line " + std::to_string(line) + ": " + message);
}

// ---- Lexer -------------------------------------------------------------------------------------

enum class Kind { end, identifier, string_id, count_id, text, number, punct };

struct Token {
    Kind kind{Kind::end};
    std::string text;
    std::int64_t number{};
    int line{1};
};

class Lexer {
public:
    explicit Lexer(std::string_view text) : text_(text) {}

    const Token& peek() {
        if (!peeked_) {
            token_ = lex();
            peeked_ = true;
        }
        return token_;
    }

    Token next() {
        peek();
        peeked_ = false;
        return token_;
    }

    [[nodiscard]] int line() const noexcept { return peeked_ ? token_.line : line_; }

    // After `=` in a strings section: returns the raw body of a hex string, or nullopt.
    std::optional<std::string> hex_body() {
        if (peeked_) fail(token_.line, "internal lexer state");
        skip_space();
        if (at_ < text_.size() && text_[at_] == '/') fail(line_, "regular expressions are not supported");
        if (at_ >= text_.size() || text_[at_] != '{') return std::nullopt;
        const auto close = text_.find('}', at_);
        if (close == std::string_view::npos) fail(line_, "unterminated hex string");
        std::string body(text_.substr(at_ + 1, close - at_ - 1));
        line_ += static_cast<int>(std::count(body.begin(), body.end(), '\n'));
        at_ = close + 1;
        return body;
    }

private:
    void skip_space() {
        while (at_ < text_.size()) {
            const auto c = text_[at_];
            if (c == '\n') {
                ++line_;
                ++at_;
            } else if (std::isspace(static_cast<unsigned char>(c))) {
                ++at_;
            } else if (text_.substr(at_, 2) == "//") {
                while (at_ < text_.size() && text_[at_] != '\n') ++at_;
            } else if (text_.substr(at_, 2) == "/*") {
                const auto end = text_.find("*/", at_ + 2);
                if (end == std::string_view::npos) fail(line_, "unterminated comment");
                line_ += static_cast<int>(std::count(text_.begin() + static_cast<std::ptrdiff_t>(at_),
                    text_.begin() + static_cast<std::ptrdiff_t>(end), '\n'));
                at_ = end + 2;
            } else {
                break;
            }
        }
    }

    static bool word(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }

    Token lex() {
        skip_space();
        Token token;
        token.line = line_;
        if (at_ >= text_.size()) return token;
        const auto c = text_[at_];
        if (c == '$' || c == '#') {
            const auto start = ++at_;
            while (at_ < text_.size() && (word(text_[at_]) || text_[at_] == '*')) ++at_;
            token.kind = c == '$' ? Kind::string_id : Kind::count_id;
            token.text = std::string(text_.substr(start, at_ - start));
            if (token.text.empty() && c == '#') fail(line_, "anonymous string counts are not supported");
            return token;
        }
        if (c == '@' || c == '!') {
            if (c == '!' && text_.substr(at_, 2) == "!=") {
                at_ += 2;
                token.kind = Kind::punct;
                token.text = "!=";
                return token;
            }
            fail(line_, std::string("string offsets and lengths (") + c + "a[i]) are not supported");
        }
        if (c == '"') {
            ++at_;
            std::string value;
            while (true) {
                if (at_ >= text_.size() || text_[at_] == '\n') fail(line_, "unterminated text string");
                const auto ch = text_[at_++];
                if (ch == '"') break;
                if (ch != '\\') {
                    value.push_back(ch);
                    continue;
                }
                if (at_ >= text_.size()) fail(line_, "unterminated escape");
                const auto escaped = text_[at_++];
                switch (escaped) {
                case 'n': value.push_back('\n'); break;
                case 't': value.push_back('\t'); break;
                case 'r': value.push_back('\r'); break;
                case '"': value.push_back('"'); break;
                case '\\': value.push_back('\\'); break;
                case 'x': {
                    if (at_ + 2 > text_.size() || !std::isxdigit(static_cast<unsigned char>(text_[at_]))
                        || !std::isxdigit(static_cast<unsigned char>(text_[at_ + 1]))) fail(line_, "invalid \\x escape");
                    value.push_back(static_cast<char>(std::stoi(std::string(text_.substr(at_, 2)), nullptr, 16)));
                    at_ += 2;
                    break;
                }
                default: fail(line_, std::string("unknown escape \\") + escaped);
                }
            }
            token.kind = Kind::text;
            token.text = std::move(value);
            return token;
        }
        if (std::isdigit(static_cast<unsigned char>(c))) {
            const auto start = at_;
            int base = 10;
            if (text_.substr(at_, 2) == "0x" || text_.substr(at_, 2) == "0X") {
                base = 16;
                at_ += 2;
            }
            const auto digits = at_;
            while (at_ < text_.size() && std::isxdigit(static_cast<unsigned char>(text_[at_]))
                && (base == 16 || std::isdigit(static_cast<unsigned char>(text_[at_])))) ++at_;
            if (at_ == digits) fail(line_, "invalid number");
            std::uint64_t value{};
            const auto result = std::from_chars(text_.data() + digits, text_.data() + at_, value, base);
            if (result.ec != std::errc{} || value > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
                fail(line_, "number out of range");
            }
            std::int64_t number = static_cast<std::int64_t>(value);
            if (text_.substr(at_, 2) == "KB") {
                number *= 1024;
                at_ += 2;
            } else if (text_.substr(at_, 2) == "MB") {
                number *= 1024 * 1024;
                at_ += 2;
            }
            if (at_ < text_.size() && word(text_[at_])) fail(line_, "invalid number suffix");
            token.kind = Kind::number;
            token.number = number;
            token.text = std::string(text_.substr(start, at_ - start));
            return token;
        }
        if (word(c)) {
            const auto start = at_;
            while (at_ < text_.size() && word(text_[at_])) ++at_;
            token.kind = Kind::identifier;
            token.text = std::string(text_.substr(start, at_ - start));
            return token;
        }
        for (const std::string_view op : {"..", "==", "!=", "<=", ">="}) {
            if (text_.substr(at_, op.size()) == op) {
                at_ += op.size();
                token.kind = Kind::punct;
                token.text = std::string(op);
                return token;
            }
        }
        if (std::string_view("{}()[]:=,<>+-").find(c) != std::string_view::npos) {
            ++at_;
            token.kind = Kind::punct;
            token.text = std::string(1, c);
            return token;
        }
        if (c == '/') fail(line_, "regular expressions and division are not supported");
        fail(line_, std::string("unexpected character '") + c + "'");
    }

    std::string_view text_;
    std::size_t at_{};
    int line_{1};
    Token token_;
    bool peeked_{};
};

// ---- Model -------------------------------------------------------------------------------------

struct Piece {
    std::uint8_t value{};
    std::uint8_t mask{0xff};
    std::uint32_t jump_min{};
    std::uint32_t jump_max{};
    bool jump{};
};

struct StringDef {
    std::string name;
    std::vector<std::vector<Piece>> variants;
    std::vector<bool> wide; // Per variant: UTF-16LE form of a text string.
    bool nocase{};
    bool fullword{};
};

struct Node {
    enum class K { constant, filesize, string, count, at, in, of, read, rule, unary_not, logic_and, logic_or, compare, add, sub };
    K k{};
    std::int64_t value{};
    std::size_t index{};
    std::vector<std::size_t> set;
    int quantifier{}; // 0 any, 1 all, 2 at least `value`
    int width{};
    bool big{};
    bool is_signed{};
    std::string op;
    std::unique_ptr<Node> a, b, c;
};

struct Rule {
    std::string name;
    std::vector<std::string> tags;
    std::vector<std::pair<std::string, std::string>> meta;
    std::vector<StringDef> strings;
    std::unique_ptr<Node> condition;
    bool is_private{};
    bool global{};
};

std::vector<Piece> parse_hex(const std::string& body, int line) {
    std::vector<Piece> pieces;
    std::string digits;
    for (std::size_t i = 0; i < body.size();) {
        const auto c = body[i];
        if (std::isspace(static_cast<unsigned char>(c))) {
            ++i;
            continue;
        }
        if (c == '(' || c == '|' || c == ')') fail(line, "hex alternatives are not supported");
        if (c == '~') fail(line, "hex negation is not supported");
        if (c == '[') {
            const auto close = body.find(']', i);
            if (close == std::string::npos) fail(line, "unterminated jump");
            const auto inside = body.substr(i + 1, close - i - 1);
            const auto dash = inside.find('-');
            Piece jump;
            jump.jump = true;
            try {
                if (dash == std::string::npos) {
                    jump.jump_min = jump.jump_max = static_cast<std::uint32_t>(std::stoul(inside));
                } else {
                    const auto low = inside.substr(0, dash);
                    const auto high = inside.substr(dash + 1);
                    if (high.find_first_not_of(" \t") == std::string::npos) fail(line, "unbounded jumps are not supported");
                    jump.jump_min = low.find_first_not_of(" \t") == std::string::npos ? 0 : static_cast<std::uint32_t>(std::stoul(low));
                    jump.jump_max = static_cast<std::uint32_t>(std::stoul(high));
                }
            } catch (const std::logic_error&) {
                fail(line, "invalid jump");
            }
            if (jump.jump_min > jump.jump_max || jump.jump_max > 1024) fail(line, "jump must be at most [0-1024]");
            if (pieces.empty()) fail(line, "a hex string cannot start with a jump");
            pieces.push_back(jump);
            i = close + 1;
            continue;
        }
        if (!std::isxdigit(static_cast<unsigned char>(c)) && c != '?') fail(line, "invalid hex string");
        if (i + 1 >= body.size()) fail(line, "hex bytes need two digits");
        const auto d = body[i + 1];
        if (!std::isxdigit(static_cast<unsigned char>(d)) && d != '?') fail(line, "hex bytes need two digits");
        const auto nibble = [](char x) { return static_cast<std::uint8_t>(std::stoi(std::string(1, x), nullptr, 16)); };
        Piece piece;
        piece.mask = static_cast<std::uint8_t>((c == '?' ? 0 : 0xf0) | (d == '?' ? 0 : 0x0f));
        piece.value = static_cast<std::uint8_t>((c == '?' ? 0 : nibble(c) << 4) | (d == '?' ? 0 : nibble(d)));
        pieces.push_back(piece);
        i += 2;
    }
    if (pieces.empty()) fail(line, "empty hex string");
    if (pieces.back().jump) fail(line, "a hex string cannot end with a jump");
    return pieces;
}

std::size_t span_of(const std::vector<Piece>& pieces) {
    std::size_t span = 0;
    for (const auto& piece : pieces) span += piece.jump ? piece.jump_max : 1;
    return span;
}

class Parser {
public:
    explicit Parser(std::string_view text) : lexer_(text) {}

    std::vector<Rule> parse() {
        std::vector<Rule> rules;
        while (lexer_.peek().kind != Kind::end) {
            const auto& token = lexer_.peek();
            if (token.kind == Kind::identifier && (token.text == "import" || token.text == "include")) {
                fail(token.line, "'" + token.text + "' is not supported: modules and includes are unavailable");
            }
            rules.push_back(rule(rules));
        }
        if (rules.empty()) fail(1, "no rule found");
        return rules;
    }

private:
    Token expect(Kind kind, const char* what) {
        auto token = lexer_.next();
        if (token.kind != kind) fail(token.line, std::string("expected ") + what);
        return token;
    }

    void expect_punct(const char* text) {
        auto token = lexer_.next();
        if (token.kind != Kind::punct || token.text != text) fail(token.line, std::string("expected '") + text + "'");
    }

    bool accept_punct(const char* text) {
        const auto& token = lexer_.peek();
        if (token.kind == Kind::punct && token.text == text) {
            lexer_.next();
            return true;
        }
        return false;
    }

    bool accept_word(const char* text) {
        const auto& token = lexer_.peek();
        if (token.kind == Kind::identifier && token.text == text) {
            lexer_.next();
            return true;
        }
        return false;
    }

    Rule rule(const std::vector<Rule>& previous) {
        Rule rule;
        while (true) {
            if (accept_word("private")) rule.is_private = true;
            else if (accept_word("global")) rule.global = true;
            else break;
        }
        const auto keyword = expect(Kind::identifier, "'rule'");
        if (keyword.text != "rule") fail(keyword.line, "expected 'rule'");
        rule.name = expect(Kind::identifier, "a rule name").text;
        for (const auto& other : previous) {
            if (other.name == rule.name) fail(keyword.line, "duplicate rule '" + rule.name + "'");
        }
        if (accept_punct(":")) {
            while (lexer_.peek().kind == Kind::identifier) rule.tags.push_back(lexer_.next().text);
        }
        expect_punct("{");
        rules_ = &previous;
        strings_ = &rule.strings;
        if (accept_word("meta")) {
            expect_punct(":");
            while (lexer_.peek().kind == Kind::identifier && lexer_.peek().text != "strings"
                && lexer_.peek().text != "condition") {
                const auto key = lexer_.next().text;
                expect_punct("=");
                auto value = lexer_.next();
                if (value.kind == Kind::punct && value.text == "-") {
                    value = expect(Kind::number, "a number");
                    value.text = "-" + value.text;
                }
                if (value.kind != Kind::text && value.kind != Kind::number
                    && !(value.kind == Kind::identifier && (value.text == "true" || value.text == "false"))) {
                    fail(value.line, "meta values are text, numbers or booleans");
                }
                rule.meta.emplace_back(key, value.text);
            }
        }
        if (accept_word("strings")) {
            expect_punct(":");
            while (lexer_.peek().kind == Kind::string_id) string_definition(rule);
        }
        const auto condition = expect(Kind::identifier, "'condition'");
        if (condition.text != "condition") fail(condition.line, "expected 'condition'");
        expect_punct(":");
        rule.condition = expression();
        expect_punct("}");
        return rule;
    }

    void string_definition(Rule& rule) {
        const auto id = lexer_.next();
        if (id.text.empty()) fail(id.line, "anonymous strings are not supported");
        if (id.text.find('*') != std::string::npos) fail(id.line, "invalid string identifier");
        for (const auto& other : rule.strings) {
            if (other.name == id.text) fail(id.line, "duplicate string $" + id.text);
        }
        expect_punct("=");
        StringDef def;
        def.name = id.text;
        if (auto hex = lexer_.hex_body()) {
            def.variants.push_back(parse_hex(*hex, id.line));
            def.wide.push_back(false);
            while (lexer_.peek().kind == Kind::identifier && is_modifier(lexer_.peek().text)) {
                const auto modifier = lexer_.next();
                fail(modifier.line, "modifier '" + modifier.text + "' does not apply to hex strings");
            }
        } else {
            const auto text = expect(Kind::text, "a text or hex string");
            if (text.text.empty()) fail(text.line, "empty text string");
            bool ascii = false, wide = false;
            while (lexer_.peek().kind == Kind::identifier && is_modifier(lexer_.peek().text)) {
                const auto modifier = lexer_.next();
                if (modifier.text == "nocase") def.nocase = true;
                else if (modifier.text == "ascii") ascii = true;
                else if (modifier.text == "wide") wide = true;
                else if (modifier.text == "fullword") def.fullword = true;
                else fail(modifier.line, "modifier '" + modifier.text + "' is not supported");
            }
            if (!wide) ascii = true;
            std::vector<Piece> narrow;
            for (const auto c : text.text) narrow.push_back({static_cast<std::uint8_t>(c), 0xff});
            if (ascii) {
                def.variants.push_back(narrow);
                def.wide.push_back(false);
            }
            if (wide) {
                std::vector<Piece> units;
                for (const auto& piece : narrow) {
                    units.push_back(piece);
                    units.push_back({0, 0xff});
                }
                def.variants.push_back(units);
                def.wide.push_back(true);
            }
        }
        for (const auto& variant : def.variants) {
            if (span_of(variant) > max_pattern_span) fail(id.line, "string longer than 4096 bytes");
        }
        rule.strings.push_back(std::move(def));
    }

    static bool is_modifier(const std::string& word) {
        return word == "nocase" || word == "ascii" || word == "wide" || word == "fullword" || word == "xor"
            || word == "base64" || word == "base64wide" || word == "private";
    }

    std::size_t string_index(const Token& token) {
        for (std::size_t i = 0; i < strings_->size(); ++i) {
            if ((*strings_)[i].name == token.text) return i;
        }
        fail(token.line, "undefined string $" + token.text);
    }

    std::unique_ptr<Node> make(Node::K k) {
        auto node = std::make_unique<Node>();
        node->k = k;
        return node;
    }

    std::unique_ptr<Node> expression() {
        auto left = conjunction();
        while (accept_word("or")) {
            auto node = make(Node::K::logic_or);
            node->a = std::move(left);
            node->b = conjunction();
            left = std::move(node);
        }
        return left;
    }

    std::unique_ptr<Node> conjunction() {
        auto left = negation();
        while (accept_word("and")) {
            auto node = make(Node::K::logic_and);
            node->a = std::move(left);
            node->b = negation();
            left = std::move(node);
        }
        return left;
    }

    std::unique_ptr<Node> negation() {
        if (accept_word("not")) {
            auto node = make(Node::K::unary_not);
            node->a = negation();
            return node;
        }
        return comparison();
    }

    std::unique_ptr<Node> comparison() {
        auto left = additive();
        const auto& token = lexer_.peek();
        if (token.kind == Kind::punct
            && (token.text == "==" || token.text == "!=" || token.text == "<" || token.text == "<="
                || token.text == ">" || token.text == ">=")) {
            auto node = make(Node::K::compare);
            node->op = lexer_.next().text;
            node->a = std::move(left);
            node->b = additive();
            return node;
        }
        return left;
    }

    std::unique_ptr<Node> additive() {
        auto left = primary();
        while (true) {
            if (accept_punct("+")) {
                auto node = make(Node::K::add);
                node->a = std::move(left);
                node->b = primary();
                left = std::move(node);
            } else if (accept_punct("-")) {
                auto node = make(Node::K::sub);
                node->a = std::move(left);
                node->b = primary();
                left = std::move(node);
            } else {
                return left;
            }
        }
    }

    std::vector<std::size_t> string_set(int line) {
        std::vector<std::size_t> set;
        if (accept_word("them")) {
            for (std::size_t i = 0; i < strings_->size(); ++i) set.push_back(i);
        } else {
            expect_punct("(");
            do {
                const auto id = expect(Kind::string_id, "a string identifier");
                if (!id.text.empty() && id.text.back() == '*') {
                    const auto prefix = id.text.substr(0, id.text.size() - 1);
                    bool any = false;
                    for (std::size_t i = 0; i < strings_->size(); ++i) {
                        if ((*strings_)[i].name.starts_with(prefix)) {
                            set.push_back(i);
                            any = true;
                        }
                    }
                    if (!any) fail(id.line, "no string matches $" + id.text);
                } else {
                    set.push_back(string_index(id));
                }
            } while (accept_punct(","));
            expect_punct(")");
        }
        if (set.empty()) fail(line, "the rule has no strings");
        return set;
    }

    std::unique_ptr<Node> quantified(int quantifier, std::int64_t count, int line) {
        auto node = make(Node::K::of);
        node->quantifier = quantifier;
        node->value = count;
        node->set = string_set(line);
        return node;
    }

    std::unique_ptr<Node> primary() {
        const auto token = lexer_.next();
        if (token.kind == Kind::punct && token.text == "(") {
            auto inner = expression();
            expect_punct(")");
            return inner;
        }
        if (token.kind == Kind::punct && token.text == "-") {
            const auto number = expect(Kind::number, "a number");
            auto node = make(Node::K::constant);
            node->value = -number.number;
            return node;
        }
        if (token.kind == Kind::number) {
            if (accept_word("of")) return quantified(2, token.number, token.line);
            auto node = make(Node::K::constant);
            node->value = token.number;
            return node;
        }
        if (token.kind == Kind::count_id) {
            auto node = make(Node::K::count);
            node->index = string_index(token);
            return node;
        }
        if (token.kind == Kind::string_id) {
            if (token.text.empty() || token.text.back() == '*') fail(token.line, "use a string set with 'of'");
            const auto index = string_index(token);
            if (accept_word("at")) {
                auto node = make(Node::K::at);
                node->index = index;
                node->a = additive();
                return node;
            }
            if (accept_word("in")) {
                auto node = make(Node::K::in);
                node->index = index;
                expect_punct("(");
                node->a = additive();
                expect_punct("..");
                node->b = additive();
                expect_punct(")");
                return node;
            }
            auto node = make(Node::K::string);
            node->index = index;
            return node;
        }
        if (token.kind == Kind::identifier) {
            const auto& word = token.text;
            if (word == "true" || word == "false") {
                auto node = make(Node::K::constant);
                node->value = word == "true";
                return node;
            }
            if (word == "filesize") return make(Node::K::filesize);
            if (word == "any" || word == "all") {
                if (!accept_word("of")) fail(token.line, "expected 'of'");
                return quantified(word == "any" ? 0 : 1, 0, token.line);
            }
            if (word == "for" || word == "entrypoint" || word == "none") {
                fail(token.line, "'" + word + "' is not supported");
            }
            static constexpr std::string_view reads[]{"uint8", "uint16", "uint32", "int8", "int16", "int32",
                "uint16be", "uint32be", "int16be", "int32be", "uint8be", "int8be"};
            if (std::ranges::find(reads, std::string_view(word)) != std::end(reads)) {
                auto node = make(Node::K::read);
                node->is_signed = !word.starts_with("u");
                node->big = word.ends_with("be");
                node->width = word.find("32") != std::string::npos ? 4 : word.find("16") != std::string::npos ? 2 : 1;
                expect_punct("(");
                node->a = additive();
                expect_punct(")");
                return node;
            }
            for (std::size_t i = 0; i < rules_->size(); ++i) {
                if ((*rules_)[i].name == word) {
                    auto node = make(Node::K::rule);
                    node->index = i;
                    return node;
                }
            }
            fail(token.line, "unknown identifier '" + word + "'");
        }
        if (token.kind == Kind::end) fail(token.line, "unexpected end of rules");
        fail(token.line, "unexpected '" + token.text + "'");
    }

    Lexer lexer_;
    const std::vector<Rule>* rules_{};
    const std::vector<StringDef>* strings_{};
};

// ---- Matching ----------------------------------------------------------------------------------

std::uint8_t lower(std::uint8_t c) { return c >= 'A' && c <= 'Z' ? static_cast<std::uint8_t>(c + 32) : c; }

bool alnum(std::uint8_t c) { return std::isalnum(c) != 0; }

// Length matched at data[0], or -1. Jumps try their shortest width first.
std::ptrdiff_t match(const std::uint8_t* data, std::size_t available, const std::vector<Piece>& pieces, std::size_t at,
    std::size_t used, bool nocase) {
    for (std::size_t i = at; i < pieces.size(); ++i) {
        const auto& piece = pieces[i];
        if (piece.jump) {
            for (auto skip = piece.jump_min; skip <= piece.jump_max; ++skip) {
                if (used + skip > available) return -1;
                const auto rest = match(data, available, pieces, i + 1, used + skip, nocase);
                if (rest >= 0) return rest;
            }
            return -1;
        }
        if (used >= available) return -1;
        auto byte = data[used];
        auto value = piece.value;
        if (nocase && piece.mask == 0xff) {
            byte = lower(byte);
            value = lower(value);
        }
        if ((byte & piece.mask) != value) return -1;
        ++used;
    }
    return static_cast<std::ptrdiff_t>(used);
}

struct StringHits {
    std::vector<Range> hits;
    std::size_t count{};
};

} // namespace

struct RuleSet::State {
    std::vector<Rule> rules;
};

RuleSet::RuleSet(std::string_view text) {
    auto state = std::make_shared<State>();
    state->rules = Parser(text).parse();
    state_ = std::move(state);
}

std::size_t RuleSet::size() const noexcept { return state_->rules.size(); }

std::vector<std::string> RuleSet::names() const {
    std::vector<std::string> out;
    for (const auto& rule : state_->rules) out.push_back(rule.name);
    return out;
}

RuleScanResult RuleSet::scan(const ByteSource& source, Range range, RuleScanOptions options, std::stop_token stop) const {
    check_range(source, range);
    check_stop(stop);
    RuleScanResult result;
    const auto& rules = state_->rules;

    // Every variant of every string, indexed by the byte it must start with.
    struct Variant {
        std::size_t rule, string;
        const std::vector<Piece>* pieces;
        bool nocase, fullword, wide;
    };
    std::vector<Variant> variants;
    std::size_t longest = 1;
    std::vector<std::vector<StringHits>> hits(rules.size());
    for (std::size_t r = 0; r < rules.size(); ++r) {
        hits[r].resize(rules[r].strings.size());
        for (std::size_t s = 0; s < rules[r].strings.size(); ++s) {
            const auto& def = rules[r].strings[s];
            for (std::size_t v = 0; v < def.variants.size(); ++v) {
                variants.push_back({r, s, &def.variants[v], def.nocase, def.fullword, def.wide[v]});
                longest = std::max(longest, span_of(def.variants[v]));
            }
        }
    }
    std::array<std::vector<std::size_t>, 256> by_first{};
    std::vector<std::size_t> anywhere;
    for (std::size_t i = 0; i < variants.size(); ++i) {
        const auto& first = variants[i].pieces->front();
        if (first.mask != 0xff) {
            anywhere.push_back(i);
            continue;
        }
        by_first[first.value].push_back(i);
        if (variants[i].nocase && std::isalpha(first.value)) {
            const auto other = static_cast<std::uint8_t>(std::islower(first.value) ? std::toupper(first.value)
                                                                                  : std::tolower(first.value));
            by_first[other].push_back(i);
        }
    }

    constexpr std::size_t chunk = 1u << 20;
    Bytes buffer;
    for (Offset scanned = 0; scanned < range.length && !variants.empty();) {
        check_stop(stop);
        const auto count = static_cast<std::size_t>(std::min<Offset>(chunk, range.length - scanned));
        const auto lead = static_cast<std::size_t>(std::min<Offset>(2, scanned));
        const auto tail = static_cast<std::size_t>(std::min<Offset>(longest + 2, range.length - scanned - count));
        buffer.resize(lead + count + tail);
        source.read(range.offset + scanned - lead, buffer);
        const auto* data = buffer.data() + lead;
        const auto available = count + tail;
        const auto attempt = [&](std::size_t index, std::size_t i) {
            const auto& variant = variants[index];
            auto& slot = hits[variant.rule][variant.string];
            if (slot.count >= options.max_matches_per_string) {
                result.complete = false;
                return;
            }
            const auto length = match(data + i, available - i, *variant.pieces, 0, 0, variant.nocase);
            if (length < 0) return;
            if (variant.fullword) {
                const auto unit = variant.wide ? 2u : 1u;
                const bool before = (scanned + i >= unit) && alnum(data[static_cast<std::ptrdiff_t>(i) - static_cast<std::ptrdiff_t>(unit)]);
                const auto end = i + static_cast<std::size_t>(length);
                const bool after = end < available && alnum(data[end]);
                if (before || after) return;
            }
            const Range found{range.offset + scanned + i, static_cast<Offset>(length)};
            ++slot.count;
            slot.hits.push_back(found); // Kept for `at` and `in`; at most max_matches_per_string.
        };
        for (std::size_t i = 0; i < count; ++i) {
            for (const auto index : by_first[data[i]]) attempt(index, i);
            for (const auto index : anywhere) attempt(index, i);
        }
        scanned += count;
    }

    // Conditions, in file order so rules can use earlier ones.
    const auto filesize = static_cast<std::int64_t>(range.length);
    std::vector<bool> outcome(rules.size());
    for (std::size_t r = 0; r < rules.size(); ++r) {
        check_stop(stop);
        const auto& rule_hits = hits[r];
        std::function<std::optional<std::int64_t>(const Node&)> eval = [&](const Node& node) -> std::optional<std::int64_t> {
            switch (node.k) {
            case Node::K::constant: return node.value;
            case Node::K::filesize: return filesize;
            case Node::K::string: return rule_hits[node.index].count != 0;
            case Node::K::count: return static_cast<std::int64_t>(rule_hits[node.index].count);
            case Node::K::rule: return outcome[node.index] ? 1 : 0;
            case Node::K::at: {
                const auto offset = eval(*node.a);
                if (!offset) return 0;
                for (const auto& hit : rule_hits[node.index].hits) {
                    if (static_cast<std::int64_t>(hit.offset - range.offset) == *offset) return 1;
                }
                return 0;
            }
            case Node::K::in: {
                const auto low = eval(*node.a);
                const auto high = eval(*node.b);
                if (!low || !high) return 0;
                for (const auto& hit : rule_hits[node.index].hits) {
                    const auto at = static_cast<std::int64_t>(hit.offset - range.offset);
                    if (at >= *low && at <= *high) return 1;
                }
                return 0;
            }
            case Node::K::of: {
                std::int64_t found = 0;
                for (const auto index : node.set) found += rule_hits[index].count != 0;
                const auto total = static_cast<std::int64_t>(node.set.size());
                if (node.quantifier == 0) return found >= 1;
                if (node.quantifier == 1) return found == total;
                return found >= node.value;
            }
            case Node::K::read: {
                const auto offset = eval(*node.a);
                if (!offset || *offset < 0 || static_cast<Offset>(*offset) + node.width > range.length) return std::nullopt;
                std::array<std::uint8_t, 4> bytes{};
                source.read(range.offset + static_cast<Offset>(*offset),
                    std::span(bytes).first(static_cast<std::size_t>(node.width)));
                std::uint64_t value = 0;
                for (int i = 0; i < node.width; ++i) {
                    const auto byte = bytes[static_cast<std::size_t>(node.big ? i : node.width - 1 - i)];
                    value = (value << 8) | byte;
                }
                if (node.is_signed) {
                    const auto sign = 1ull << (node.width * 8 - 1);
                    return static_cast<std::int64_t>((value ^ sign) - sign);
                }
                return static_cast<std::int64_t>(value);
            }
            case Node::K::unary_not: {
                const auto value = eval(*node.a);
                return value && *value != 0 ? 0 : 1;
            }
            case Node::K::logic_and: {
                const auto left = eval(*node.a);
                if (!left || *left == 0) return 0;
                const auto right = eval(*node.b);
                return right && *right != 0;
            }
            case Node::K::logic_or: {
                const auto left = eval(*node.a);
                if (left && *left != 0) return 1;
                const auto right = eval(*node.b);
                return right && *right != 0;
            }
            case Node::K::add:
            case Node::K::sub: {
                const auto left = eval(*node.a);
                const auto right = eval(*node.b);
                if (!left || !right) return std::nullopt;
                return node.k == Node::K::add ? *left + *right : *left - *right;
            }
            case Node::K::compare: {
                const auto left = eval(*node.a);
                const auto right = eval(*node.b);
                if (!left || !right) return 0;
                const auto& op = node.op;
                return op == "==" ? *left == *right : op == "!=" ? *left != *right : op == "<" ? *left < *right
                    : op == "<=" ? *left <= *right : op == ">" ? *left > *right : *left >= *right;
            }
            }
            return 0;
        };
        const auto value = eval(*rules[r].condition);
        outcome[r] = value && *value != 0;
    }
    for (std::size_t r = 0; r < rules.size(); ++r) {
        if (rules[r].global && !outcome[r]) return {{}, result.complete};
    }
    for (std::size_t r = 0; r < rules.size(); ++r) {
        if (!outcome[r] || rules[r].is_private) continue;
        RuleMatch match{rules[r].name, rules[r].tags, rules[r].meta, {}};
        for (std::size_t s = 0; s < rules[r].strings.size(); ++s) {
            const auto& found = hits[r][s].hits;
            for (std::size_t i = 0; i < found.size() && i < options.max_reported_per_string; ++i) {
                match.strings.push_back({"$" + rules[r].strings[s].name, found[i]});
            }
        }
        result.matches.push_back(std::move(match));
    }
    return result;
}

} // namespace cybinarylab
