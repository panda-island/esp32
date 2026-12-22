#pragma once
#include <string>
#include <vector>
#include <stdint.h>
constexpr int DEFAULT_LOAN_MINUTES = 7 * 24 * 60;
constexpr int MAX_LOAN_MINUTES = 365 * 24 * 60;
inline bool validLoanMinutes(int minutes) { return minutes >= 1 && minutes <= MAX_LOAN_MINUTES; }
struct Person {
  std::string uid, name, issue;
  int quota, loanMinutes;
  Person(std::string u, std::string n, int q = 3, int minutes = DEFAULT_LOAN_MINUTES, std::string issuance = "")
      : uid(u), name(n), issue(issuance), quota(q), loanMinutes(minutes) {}
};
struct Item { std::string uid, name, category, borrower; int64_t due; int pendingMinutes = 0; Item(std::string u,std::string n,std::string c,std::string b="",int64_t d=0):uid(u),name(n),category(c),borrower(b),due(d){} };
struct Model {
  std::vector<Person> people;
  std::vector<Item> items;
  int person(const std::string& uid) const { for(size_t i=0;i<people.size();++i) if(people[i].uid==uid) return i; return -1; }
  int item(const std::string& uid) const { for(size_t i=0;i<items.size();++i) if(items[i].uid==uid) return i; return -1; }
  int borrowed(const std::string& uid) const { int n=0; for(const auto& i:items) if(i.borrower==uid) ++n; return n; }
  bool addPerson(Person p) { if(people.size()>=20 || person(p.uid)>=0 || item(p.uid)>=0 || p.quota<1 || p.quota>20 || !validLoanMinutes(p.loanMinutes)) return false; people.push_back(p); return true; }
  bool addItem(Item i) { if(items.size()>=50 || person(i.uid)>=0 || item(i.uid)>=0) return false; items.push_back(i); return true; }
  const char* removeCard(const std::string& uid) {
    int itemIndex = item(uid);
    if (itemIndex >= 0) {
      if (!items[itemIndex].borrower.empty()) return "ITEM_STILL_BORROWED";
      items.erase(items.begin() + itemIndex);
      return nullptr;
    }
    int personIndex = person(uid);
    if (personIndex < 0) return "UID_NOT_FOUND";
    if (borrowed(uid) > 0) return "USER_HAS_LOANS";
    people.erase(people.begin() + personIndex);
    return nullptr;
  }
  // Return an English result code for serial/OLED; the browser provides Chinese labels.
  std::string transact(const std::string& user,const std::string& tag,bool returning,int64_t now) {
    int p=person(user), i=item(tag);
    if(p<0) return "NO_USER";
    if(i<0) return "UNKNOWN_ITEM";
    auto& it=items[i];
    if(returning) {
      if(it.borrower.empty()) return "NOT_BORROWED";
      if(it.borrower!=user) return "WRONG_OWNER";
      it.borrower.clear(); it.due=0; it.pendingMinutes=0; return "RETURNED";
    }
    if(!it.borrower.empty()) return "UNAVAILABLE";
    if(borrowed(user)>=people[p].quota) return "QUOTA_REACHED";
    it.borrower=user; it.due=now>0 ? now+int64_t(people[p].loanMinutes)*60 : 0;
    it.pendingMinutes=now>0 ? 0 : people[p].loanMinutes;
    return "BORROWED";
  }
};
