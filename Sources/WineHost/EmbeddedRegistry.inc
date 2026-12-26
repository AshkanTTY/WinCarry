/* Original WinCarry namespace setup, compiled inside Wine registry.c so its
 * existing key implementation owns the objects. No desktop prefix files, CWD
 * changes, save timers, fabricated settings, or host registry are involved. */
void wc_server_init_registry(void)
{
    static const WCHAR root[] = u"\\Registry";
    static const WCHAR machine[] = u"Machine";
    static const WCHAR defaults[] = u"User\\.Default";
    const struct unicode_str root_name = { root, sizeof(root)-sizeof(WCHAR) };
    const struct unicode_str machine_name = { machine, sizeof(machine)-sizeof(WCHAR) };
    const struct unicode_str default_name = { defaults, sizeof(defaults)-sizeof(WCHAR) };
    struct unicode_str user_name;
    WCHAR *user_path;
    struct key *key;
    root_key = create_key_object(NULL, &root_name, OBJ_PERMANENT, 0, current_time, NULL);
    if (!root_key) wc_server_abort();
    release_object(root_key);
    prefix_type = PREFIX_64BIT;
    key = create_key_recursive(root_key, &machine_name, current_time);
    if (!key) wc_server_abort();
    release_object(key);
    key = create_key_recursive(root_key, &default_name, current_time);
    if (!key) wc_server_abort();
    release_object(key);
    user_path = format_user_registry_path(&local_user_sid, &user_name);
    if (!user_path) wc_server_abort();
    key = create_key_recursive(root_key, &user_name, current_time);
    free(user_path);
    if (!key) wc_server_abort();
    release_object(key);
}
