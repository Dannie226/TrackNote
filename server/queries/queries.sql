-- name: GetSubjectUserID :one
select user_id from user_oidc_auth where unique_id=$1 and issuer=$2;

-- name: GetBasicInfoByUsername :one
select user_id, username, password_salt, password_hash, verify_string from user_basic_auth where username_hash=$1;

-- name: GetPasswordInfo :one
select password_salt, password_hash from user_basic_auth where user_id=$1;

-- name: UpdatePasswordInfo :execrows
update user_basic_auth set password_hash=$1, password_salt=$2 where user_id=$3;

-- name: GetUserIDByEmail :one
select id from users where email_hash=$1;

-- name: GetUserInfo :one
select email, email_hash, exists (select 1 from user_basic_auth where user_id=$1) as has_password
from users where id=$1;

-- name: UserHasBasicInfo :one
select exists (select 1 from user_basic_auth where user_id=$1);

-- name: HasBasicInfo :one
select exists (select 1 from user_basic_auth where username_hash=$1);

-- name: HasEmail :one
select exists (select 1 from users where email_hash=$1);

-- name: UpdateUserEmail :exec
update users set email=$1, email_hash=$2 where id=$3;

-- name: UpdateUsername :exec
update user_basic_auth set username=$1, username_hash=$2 where user_id=$3;

-- name: CreateBasicInfo :exec
insert into user_basic_auth (
    user_id,
    username_hash,
    username,
    password_hash,
    password_salt,
    verify_string,
    verify_expiry
) values ($1, $2, $3, $4, $5, $6, $7);

-- name: GetBasicEmailVerificationInfo :one
select user_id, verify_expiry from user_basic_auth
inner join users on user_basic_auth.user_id=users.id
where user_basic_auth.verify_string=$1;

-- name: VerifyUserEmail :exec
update user_basic_auth set verify_string=NULL, verify_expiry=NULL where user_id=$1;

-- name: DeleteIfExpired :exec
delete from users using user_basic_auth
where users.id=user_basic_auth.user_id
and users.id=$1 and user_basic_auth.verify_expiry is not null;

-- name: DeleteUser :exec
delete from users where id=$1;

-- name: CreateOIDCInfo :exec
insert into user_oidc_auth (user_id, issuer, unique_id) values ($1, $2, $3);

-- name: CreateUser :one
insert into users(email_hash, email) values ($1, $2) returning id;

-- name: AddOIDCAuthState :exec
insert into oidc_auth_states (issuer, state, client_nonce) values ($1, $2, $3);

-- name: DeleteOIDCAuthState :one
delete from oidc_auth_states where state=$1 and issuer=$2 returning client_nonce;

-- name: ValidateUserSession :one
select user_id from user_sessions where session_id=$1 and session_expiry>=now();

-- name: SetUserSession :exec
insert into user_sessions (user_id, session_id, session_expiry)
values ($1, $2, $3) on conflict (user_id) do update set
session_id=EXCLUDED.session_id, session_expiry=EXCLUDED.session_expiry;

-- name: ResetSessionExpiry :exec
update user_sessions set session_expiry=$1 where user_id=$2;

-- name: GetKey :one
select id, key_cipher from keys where name=$1;

-- name: AddKey :one
insert into keys (name, key_cipher) values ($1, $2) returning id;

-- name: DeleteKey :execrows
delete from keys where name=$1;

-- name: HasKey :one
select exists (select 1 from keys where name=$1);

-- name: GetNoteID :one
select id from notes where owner=$1 and name_hash=$2;

-- name: AddNoteSharedWith :exec
insert into note_shared_with(note_id, user_id, permission) values ($1, $2, $3);

-- name: GetSharePermission :one
select permission from note_shared_with where user_id=$1 and note_id=$2;

-- name: UpdateSharePermission :execrows
update note_shared_with set permission=$1 where user_id=$2 and note_id=$3;

-- name: GetSharedWith :many
select users.email, users.email_hash, note_shared_with.permission
from note_shared_with
inner join users on users.id=note_shared_with.user_id
where note_id=$1;

-- name: RemoveNoteSharedWith :exec
delete from note_shared_with where note_id=$1 and user_id=$2;

-- name: CreateNoteInfo :exec
insert into notes (
    key, iv,
    owner, name_hash, name,
    object_id,
    copied_from, copy_date,
    last_update
)values ($1, $2, $3, $4, $5, $6, $7, $8, now());

-- name: SetNoteName :exec
update notes set name=$1, name_hash=$2 where id=$3;

-- name: SetNoteUpdate :exec
update notes set last_update=now() where id=$1;

-- name: GetNoteUpdate :exec
select last_update from notes where id=$1;

-- name: SetNoteCollab :exec
update notes set collab=$1 where id=$2;

-- name: GetNoteCollab :one
select collab from notes where id=$1;

-- name: GetNoteInfo :one
select id, object_id, key, iv from notes where owner=$1 and name_hash=$2;

-- name: GetNoteName :one
select name, name_hash, owner from notes where id=$1;

-- name: DeleteNote :execrows
delete from notes where id=$1;

-- name: CreateUploadToken :exec
insert into upload_tokens(token, user_id, expiry) values ($1, $2, $3);

-- name: GetUploadTokenId :one
select id from upload_tokens where token=$1 and user_id=$2 and expiry>$3;

-- name: DeleteUploadToken :exec
delete from upload_tokens where id=$1;

-- name: PublishNote :exec
insert into public_notes(note_id, public_id) values ($1, $2);

-- name: UnpublishNote :execrows
delete from public_notes where note_id=$1;

-- name: GetPublishID :one
select public_id from notes
inner join public_notes on public_notes.note_id=notes.id
where owner=$1 and name_hash=$2;

-- name: GetPublishedNote :one
select notes.id, notes.last_update, notes.owner,
notes.name, notes.name_hash from public_notes
inner join notes on notes.id=public_notes.note_id
where public_id=$1;

-- name: GetPublishedCopyInfo :one
select n.object_id, n.name, n.name_hash, n.owner
from public_notes as pn inner join notes as n on n.id=pn.note_id
where public_id=$1;

-- name: GetOwnedNotes :many
select notes.name, notes.name_hash, notes.copied_from, notes.copy_date,
exists (select 1 from public_notes where note_id=notes.id)
from notes where notes.owner=$1;

-- name: GetUserEmail :one
select email, email_hash from users where id=$1;

-- name: GetSharedNotes :many
select users.email, users.email_hash, users.id,
notes.name, notes.name_hash, s.permission
from note_shared_with as s
inner join notes on notes.id=s.note_id
inner join users on users.id=notes.owner
where s.user_id=$1;

-- name: CreatePluginInfo :one
insert into plugins (
    key, iv, owner,
    name, description,
    checksum, object_id
) values ($1, $2, $3, $4, $5, $6, $7) returning id;

-- name: GetPluginInfo :one
select id, description, key, iv, object_id from plugins where owner=$1 and name=$2;

-- name: GetPluginChecksum :one
select checksum from plugins where owner=$1 and name=$2;

-- name: GetPlugins :many
select plugins.name, plugins.description,
users.email as owner_email, users.email_hash as owner_email_hash
from plugins inner join users on users.id=plugins.owner
where name like concat('%', sqlc.arg(search_string)::text, '%') escape '\';

-- name: UpdatePluginDescription :exec
update plugins set description=$1 where id=$2;

-- name: UpdatePluginChecksum :exec
update plugins set checksum=$1 where id=$2;

-- name: DeletePlugin :execrows
delete from plugins where id=$1;

-- name: AddDeleteToken :exec
insert into delete_tokens(token, user_id, expiry) values ($1, $2, $3);

-- name: RemoveDeleteToken :one
delete from delete_tokens where token=$1 returning user_id, expiry;

-- name: DeleteUserNotes :many
delete from notes where owner=$1 returning object_id;

-- name: DeleteUserPlugins :many
delete from plugins where owner=$1 returning object_id;

-- name: CreateEmailUpdateToken :exec
insert into email_update_tokens(
    user_id, update_token, new_email,
    new_email_hash, expiry
) values ($1, $2, $3, $4, $5);

-- name: RemoveUpdateToken :one
delete from email_update_tokens where update_token=$1 returning user_id, new_email, new_email_hash, expiry;
