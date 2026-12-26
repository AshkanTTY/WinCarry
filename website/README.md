# WinCarry website

A responsive, dependency-free static website. No analytics, cookies, external fonts, or paid APIs are configured.

Preview from the repository root:

```sh
python3 -m http.server 8080 --directory website
```

## Publish from this repository

GitHub Pages from a **private repository requires GitHub Pro or another eligible paid plan**. Do not make the app repository public to enable Pages.

If the account already has an eligible plan, go to repository Settings → Pages → Source → GitHub Actions. When ready to publish, run the “Publish WinCarry website” workflow manually. Ordinary commits and pushes do not publish the website. Only `website/` is deployed; app source and dependencies are excluded. Private-repository Actions use the account's included minutes; check billing controls before running if zero additional spending is required.

## Free hosting while the app stays private

On GitHub Free, publish **only the website** to a separate public repository such as `WinCarry-site`. The app repository stays private. Copy `website/`, `scripts/verify-website.py`, and `.github/workflows/website.yml` into that repository, then choose GitHub Actions under Settings → Pages. Standard Actions runners and Pages hosting are free for public repos. No custom domain purchase is necessary. Run the publishing workflow manually after pushing; ordinary pushes do not publish.

The deployment workflow inserts its actual canonical URL, social-card URL, robots file, and sitemap automatically in the deployment checkout. No secrets or app binaries are published. Public visitors cannot access releases in the private app repository; add a download link only when a publicly accessible, tested release exists.

Content currently describes an experimental launcher. Update the status, FAQ, and release section as real device testing establishes capabilities.
