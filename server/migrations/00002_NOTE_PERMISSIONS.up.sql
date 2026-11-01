-- Shared with me looks notes up by user, which the (note_id, user_id) key can't do
create index note_shared_with_user on note_shared_with(user_id);
