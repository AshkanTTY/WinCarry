/* Original native ARM64 address policy for the directly mapped PE layout.
 * The ARM64EC port defines a separate emulation-aware helper; native ARM64
 * addresses already identify their final mapping and require no redirection.
 * This function does not implement module loading or make Wine initialized.
 */
void *xlate_ios_jit(void *address) { return address; }
