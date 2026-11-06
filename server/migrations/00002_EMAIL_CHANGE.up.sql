create table email_update_tokens (
    user_id bigint primary key references users(id) on delete cascade,
    update_token bytea not null unique,
    new_email bytea not null,
    new_email_hash bytea not null,
    expiry timestamptz not null
);
