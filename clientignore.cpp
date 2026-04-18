#include <znc/Client.h>
#include <znc/Message.h>
#include <znc/Modules.h>
#include <znc/IRCNetwork.h>
#include <map>
#include <vector>

class CClientIgnoreMod : public CModule {
private:
    std::map<CString, CString> m_ClientRules;

    void SaveRules() {
        ClearNV(); 
        for (const auto& pair : m_ClientRules) {
            SetNV(pair.first, pair.second);
        }
    }

    void LoadRules() {
        for (auto it = BeginNV(); it != EndNV(); ++it) {
            m_ClientRules[it->first] = it->second;
        }
    }

public:
    MODCONSTRUCTOR(CClientIgnoreMod) {
        AddHelpCommand();
        AddCommand("Add", static_cast<CModCommand::ModCmdFunc>(&CClientIgnoreMod::OnAddCommand), 
            "[clientid] [channel] <actions>", 
            "Add rules. Actions: J(Join), P(Part), Q(Quit), K(Kick), B(Ban), C(Channel Modes), U(User Modes).");
        
        AddCommand("Del", static_cast<CModCommand::ModCmdFunc>(&CClientIgnoreMod::OnDelCommand), 
            "[clientid] [channel]", 
            "Removes a rule. Omit arguments to use your current client or * wildcard.");
        
        AddCommand("List", static_cast<CModCommand::ModCmdFunc>(&CClientIgnoreMod::OnListCommand), 
            "", 
            "Lists all configured ignores.");
    }

    bool OnLoad(const CString& sArgs, CString& sMessage) override {
        LoadRules();
        return true;
    }

    void OnAddCommand(const CString& sLine) {
        if (sLine.Token(1).empty()) {
            PutModule("Usage: Add [clientid] [channel] <actions (J, P, Q, K, B, C, U)>");
            return;
        }

        std::vector<CString> vTargets;
        CString sFilteredActions = "";

        // Parser: Sort tokens into targets (clients/channels) and actions
        // Loop continuously until sLine.Token(i) returns an empty string
        for (int i = 1; ; ++i) {
            CString sToken = sLine.Token(i);
            
            // Break the loop when we run out of words to parse
            if (sToken.empty()) {
                break;
            }

            CString sUpper = sToken.AsUpper();
            
            if (sUpper == "J" || sUpper == "JOIN") sFilteredActions += "J";
            else if (sUpper == "P" || sUpper == "PART") sFilteredActions += "P";
            else if (sUpper == "Q" || sUpper == "QUIT") sFilteredActions += "Q";
            else if (sUpper == "K" || sUpper == "KICK") sFilteredActions += "K";
            else if (sUpper == "B" || sUpper == "BAN") sFilteredActions += "B";
            else if (sUpper == "C" || sUpper == "CMODE") sFilteredActions += "C";
            else if (sUpper == "U" || sUpper == "UMODE") sFilteredActions += "U";
            else vTargets.push_back(sToken.AsLower());
        }

        if (sFilteredActions.empty()) {
            PutModule("Error: You must specify at least one action (J, P, Q, K, B, C, U).");
            return;
        }

        CString sClientId, sChannel;
        CClient* pClient = GetClient();
        CString sCurrentId = pClient ? pClient->GetIdentifier().AsLower() : "*";
        if (sCurrentId.empty()) sCurrentId = "*";

        if (vTargets.empty()) {
            sClientId = sCurrentId;
            sChannel = "*";
        } else if (vTargets.size() == 1) {
            CString t = vTargets[0];
            // If it starts with an IRC channel prefix, they omitted the clientid
            if (!t.empty() && (t[0] == '#' || t[0] == '&' || t[0] == '+' || t[0] == '!')) {
                sClientId = sCurrentId;
                sChannel = t;
            } else {
                sClientId = t;
                sChannel = "*";
            }
        } else {
            sClientId = vTargets[0];
            sChannel = vTargets[1];
        }

        if (sClientId.empty()) sClientId = "*";
        if (sChannel.empty()) sChannel = "*";

        CString sKey = sClientId + " " + sChannel;
        m_ClientRules[sKey] = sFilteredActions;
        SaveRules();
        
        CString sDispClient = (sClientId == "*") ? "<ALL CLIENTS>" : sClientId;
        CString sDispChan = (sChannel == "*") ? "<ALL CHANNELS>" : sChannel;
        PutModule("Added rule for Client: " + sDispClient + " | Channel: " + sDispChan + " | Blocking: " + sFilteredActions);
    }


    void OnDelCommand(const CString& sLine) {
        CString sToken1 = sLine.Token(1).AsLower();
        CString sToken2 = sLine.Token(2).AsLower();
        
        CString sClientId, sChannel;
        CClient* pClient = GetClient();
        CString sCurrentId = pClient ? pClient->GetIdentifier().AsLower() : "*";
        if (sCurrentId.empty()) sCurrentId = "*";

        if (sToken1.empty()) {
            sClientId = sCurrentId;
            sChannel = "*";
        } else if (sToken2.empty()) {
            if (!sToken1.empty() && (sToken1[0] == '#' || sToken1[0] == '&' || sToken1[0] == '+' || sToken1[0] == '!')) {
                sClientId = sCurrentId;
                sChannel = sToken1;
            } else {
                sClientId = sToken1;
                sChannel = "*";
            }
        } else {
            sClientId = sToken1;
            sChannel = sToken2;
        }

        CString sKey = sClientId + " " + sChannel;

        if (m_ClientRules.erase(sKey)) {
            SaveRules();
            PutModule("Removed rule mapping for [" + sClientId + "] on [" + sChannel + "].");
        } else {
            PutModule("Error: No rule found for [" + sClientId + "] on [" + sChannel + "].");
        }
    }

    void OnListCommand(const CString& sLine) {
        if (m_ClientRules.empty()) {
            PutModule("No ignores configured.");
            return;
        }

        CTable Table;
        Table.AddColumn("ClientID");
        Table.AddColumn("Channel");
        Table.AddColumn("Blocked Actions");

        for (const auto& pair : m_ClientRules) {
            CString sClientId = pair.first.Token(0);
            CString sChannel = pair.first.Token(1);

            Table.AddRow();
            Table.SetCell("ClientID", (sClientId == "*") ? "<ALL>" : sClientId);
            Table.SetCell("Channel", (sChannel == "*") ? "<ALL>" : sChannel);
            Table.SetCell("Blocked Actions", pair.second);
        }
        PutModule(Table);
    }

    EModRet OnSendToClientMessage(CMessage& Message) override {
        // If there are no rules in memory, skip everything instantly.
        if (m_ClientRules.empty()) {
            return CONTINUE;
        }

        CMessage::Type eType = Message.GetType();

        // Fast boolean check before allocating ANY CString memory.
        // If it isn't one of the 5 event types we care about, drop out instantly.
        if (eType != CMessage::Type::Join && 
            eType != CMessage::Type::Part && 
            eType != CMessage::Type::Quit && 
            eType != CMessage::Type::Kick && 
            eType != CMessage::Type::Mode) {
            return CONTINUE;
        }
    
        CString sEventChannel = "*";
        CString sActionsToCheck = "";
        
        if (eType == CMessage::Type::Join) {
            sActionsToCheck = "J";
            sEventChannel = Message.GetParam(0).AsLower();
        } else if (eType == CMessage::Type::Part) {
            sActionsToCheck = "P";
            sEventChannel = Message.GetParam(0).AsLower();
        } else if (eType == CMessage::Type::Quit) {
            sActionsToCheck = "Q";
        } else if (eType == CMessage::Type::Kick) {
            sActionsToCheck = "K";
            sEventChannel = Message.GetParam(0).AsLower();
        } else if (eType == CMessage::Type::Mode) {
            CString sTarget = Message.GetParam(0).AsLower();
            bool isChannel = (!sTarget.empty() && (sTarget[0] == '#' || sTarget[0] == '&' || sTarget[0] == '+' || sTarget[0] == '!'));            
            if (isChannel) {
                sEventChannel = sTarget;
                sActionsToCheck = "C"; // C will match any channel mode
                
                // If it's specifically a ban, we add B so rules that only block B will also match
                if (Message.GetParam(1).Contains("b")) {
                    sActionsToCheck += "B"; 
                }
            } else {
                // User modes have no channel context
                sEventChannel = "*";
                sActionsToCheck = "U";
            }
        } else {
            return CONTINUE; 
        }

        CClient* pClient = Message.GetClient();
        if (!pClient) return CONTINUE;

        // SAFETY CHECK: NEVER BLOCK OUR OWN ACTIONS
        CIRCNetwork* pNetwork = pClient->GetNetwork();
        if (pNetwork) {
            // Get your current nickname on this network
            CString sMyNick = pNetwork->GetCurNick().AsLower();
            // Get the nickname of the person triggering the event
            CString sEventNick = Message.GetNick().GetNick().AsLower();
            
            // If the person triggering the event is US, let it pass!
            if (!sEventNick.empty() && sEventNick == sMyNick) {
                return CONTINUE; 
            }
        }

        CString sClientId = pClient->GetIdentifier().AsLower();
        if (sClientId.empty()) sClientId = "*"; 

        // Lambda helper to check if a specific client+chan map contains ANY of the flagged actions
        auto checkRule = [&](const CString& client, const CString& chan) -> bool {
            CString sKey = client + " " + chan;
            auto it = m_ClientRules.find(sKey);
            if (it != m_ClientRules.end()) {
                if (sActionsToCheck.Contains("J") && it->second.Contains("J")) return true;
                if (sActionsToCheck.Contains("P") && it->second.Contains("P")) return true;
                if (sActionsToCheck.Contains("Q") && it->second.Contains("Q")) return true;
                if (sActionsToCheck.Contains("K") && it->second.Contains("K")) return true;
                if (sActionsToCheck.Contains("B") && it->second.Contains("B")) return true;
                if (sActionsToCheck.Contains("C") && it->second.Contains("C")) return true;
                if (sActionsToCheck.Contains("U") && it->second.Contains("U")) return true;
            }
            return false;
        };

        if (checkRule(sClientId, sEventChannel)) return HALTCORE; // 1. Specific Client + Specific Chan
        if (checkRule(sClientId, "*")) return HALTCORE;           // 2. Specific Client + All Chans
        if (checkRule("*", sEventChannel)) return HALTCORE;       // 3. All Clients + Specific Chan
        if (checkRule("*", "*")) return HALTCORE;                 // 4. All Clients + All Chans

        return CONTINUE;
    }
};

template<> void TModInfo<CClientIgnoreMod>(CModInfo& Info) {
    Info.SetWikiPage("clientignore");
    Info.SetHasArgs(false);
    Info.AddType(CModInfo::UserModule);
    Info.AddType(CModInfo::NetworkModule);
}

MODULEDEFS(CClientIgnoreMod, "Hide J/P/Q/K/B/C/U messages per ClientID and Channel")
