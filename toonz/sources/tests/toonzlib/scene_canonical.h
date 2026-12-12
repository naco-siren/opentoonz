#pragma once

// A saved scene (.tnz) in a form that does not depend on the order of the
// sets the program writes in pointer order (step 19e of
// doc/nexttoonz_core_noqt.md). Saving the same scene twice does not give
// the same bytes: the cast folder's levels and the fx dag's internal and
// terminal fxs are std::sets of pointers (nexttoonz_known_issues.md, "not
// bugs"), and since an object is written in full where it first appears and
// numbered in that order, the ids and the nesting change with them.
//
// canonicalScene() reads the file's elements and gives:
//   - the file with every object (an element with an id) replaced by a
//     name of its own, "@<tag>:<its fxId, name or first word>", and the
//     children of those sets sorted;
//   - then every object, by that name, written the same way.
// Text is kept token by token (the line breaks and indentation, which
// follow the nesting, are not). Two saves are the same scene when their
// canonical forms are equal.

#include <algorithm>
#include <cctype>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace nexttoonz_test {
namespace canonical {

struct Node {
  std::string tag;
  std::map<std::string, std::string> attrs;
  bool closed = false;  // <tag ... />
  // in order: text tokens (child == nullptr) and elements
  std::vector<std::pair<std::string, std::unique_ptr<Node>>> items;
};

class Parser {
  const std::string& s;
  size_t i = 0;

  void blanks() {
    while (i < s.size() && std::isspace((unsigned char)s[i])) ++i;
  }
  std::string ident() {
    size_t b = i;
    while (i < s.size() && (std::isalnum((unsigned char)s[i]) || s[i] == '_' ||
                            s[i] == '.' || s[i] == '-'))
      ++i;
    return s.substr(b, i - b);
  }
  std::string quoted() {
    const char q = s[i++];
    std::string v;
    while (i < s.size() && s[i] != q) {
      if (s[i] == '\\' && i + 1 < s.size()) v += s[i++];
      v += s[i++];
    }
    ++i;
    return v;
  }

public:
  explicit Parser(const std::string& text) : s(text) {}

  // the content of an element up to its end tag (or the end)
  void content(Node& n) {
    for (;;) {
      blanks();
      if (i >= s.size()) return;
      if (s[i] == '<') {
        if (s.compare(i, 2, "</") == 0) {
          i = s.find('>', i) + 1;
          return;
        }
        if (s.compare(i, 2, "<?") == 0) {
          i = s.find("?>", i) + 2;
          continue;
        }
        ++i;
        std::unique_ptr<Node> c(new Node);
        c->tag = ident();
        for (;;) {
          blanks();
          if (s[i] == '>') {
            ++i;
            break;
          }
          if (s[i] == '/') {
            i += 2;
            c->closed = true;
            break;
          }
          std::string name = ident();
          blanks();
          ++i;  // '='
          blanks();
          c->attrs[name] = quoted();
        }
        if (!c->closed) content(*c);
        n.items.emplace_back(std::string(), std::move(c));
        continue;
      }
      // a text token: a quoted string, or up to a blank or a tag
      size_t b = i;
      if (s[i] == '"')
        quoted();
      else
        while (i < s.size() && !std::isspace((unsigned char)s[i]) &&
               s[i] != '<')
          ++i;
      n.items.emplace_back(s.substr(b, i - b), nullptr);
    }
  }
};

class Canonical {
  std::map<std::string, const Node*> m_objects;  // id -> the full element
  std::map<std::string, std::string> m_names;    // id -> its name
  std::map<std::string, std::string> m_written;  // name -> canonical

  static bool isSet(const Node& n, const Node* parent) {
    return n.tag == "internal" || n.tag == "terminal" ||
           (n.tag == "levels" && parent && parent->tag == "folder");
  }

  void collect(const Node& n) {
    auto it = n.attrs.find("id");
    if (it != n.attrs.end() && !n.items.empty()) m_objects[it->second] = &n;
    for (auto& item : n.items)
      if (item.second) collect(*item.second);
  }

  static std::string childText(const Node& n, const std::string& tag) {
    for (auto& item : n.items)
      if (item.second && item.second->tag == tag)
        for (auto& t : item.second->items)
          if (!t.second) return t.first;
    return "";
  }

  std::string nameOf(const std::string& id) {
    auto known = m_names.find(id);
    if (known != m_names.end()) return known->second;
    auto it = m_objects.find(id);
    std::string name;
    if (it == m_objects.end())
      name = "?" + id;
    else {
      const Node& n    = *it->second;
      std::string what = childText(n, "fxId");
      if (what.empty()) what = childText(n, "name");
      if (what.empty() && n.attrs.count("name")) what = n.attrs.at("name");
      if (what.empty())
        for (auto& item : n.items)
          if (!item.second) {
            what = item.first;
            break;
          }
      if (what.empty()) what = "#" + id;
      name = "@" + n.tag + ":" + what;
    }
    m_names[id] = name;
    return name;
  }

  std::string write(const Node& n, const Node* parent) {
    std::string out = "<" + n.tag;
    for (auto& a : n.attrs)
      if (a.first != "id") out += " " + a.first + "='" + a.second + "'";
    out += ">";
    std::vector<std::string> parts;
    for (auto& item : n.items) {
      if (!item.second) {
        parts.push_back(item.first);
        continue;
      }
      const Node& c = *item.second;
      auto id       = c.attrs.find("id");
      if (id != c.attrs.end()) {
        const std::string name = nameOf(id->second);
        if (!c.items.empty() && !m_written.count(name)) {
          m_written[name] = "";  // (cycles)
          m_written[name] = write(c, &n);
        }
        parts.push_back(name);
      } else
        parts.push_back(write(c, &n));
    }
    if (isSet(n, parent)) std::sort(parts.begin(), parts.end());
    for (auto& p : parts) out += " " + p;
    return out + " </" + n.tag + ">";
  }

public:
  std::string of(const std::string& text) {
    Node root;
    Parser(text).content(root);
    collect(root);
    // a name two objects would share: those get their ids too
    std::map<std::string, int> uses;
    for (auto& o : m_objects) ++uses[nameOf(o.first)];
    for (auto& o : m_objects)
      if (uses[m_names[o.first]] > 1) m_names[o.first] += "#" + o.first;
    std::string file = write(root, nullptr);
    std::ostringstream os;
    os << file << "\n";
    for (auto& w : m_written) os << w.first << " = " << w.second << "\n";
    return os.str();
  }
};

}  // namespace canonical

inline std::string canonicalScene(const std::string& tnz) {
  return canonical::Canonical().of(tnz);
}

}  // namespace nexttoonz_test
