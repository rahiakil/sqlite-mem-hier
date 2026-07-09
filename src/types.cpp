#include "memhier/types.hpp"

namespace memhier {

ScopeLevel Scope::level() const {
  if (!turn_id.empty()) return ScopeLevel::Turn;
  if (!agent_id.empty()) return ScopeLevel::Agent;
  if (!session_id.empty()) return ScopeLevel::Session;
  return ScopeLevel::User;
}

bool Scope::matches(const Scope& filter) const {
  if (!filter.user_id.empty() && user_id != filter.user_id) return false;
  if (!filter.session_id.empty() && session_id != filter.session_id) return false;
  if (!filter.agent_id.empty() && agent_id != filter.agent_id) return false;
  if (!filter.turn_id.empty() && turn_id != filter.turn_id) return false;
  return true;
}

}  // namespace memhier
