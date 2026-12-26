# Looks library

The private online library for the timer's Themes page. It runs on Cloudflare's free plan as one Worker
and one D1 database. The look files themselves are never in this repository.

* `/admin` is your page: add looks, hide or delete them, and make or switch off customer codes.
* `/api/looks` is what the timer's page reads. It needs a customer code.

## Set up (once)

[![Deploy to Cloudflare](https://deploy.workers.cloudflare.com/button)](https://deploy.workers.cloudflare.com/?url=https://github.com/1leetadmin/profitec-go-waterlevel-shottimer/tree/looks-page/library)

1. Press the button and sign in to Cloudflare, or make a free account.
2. Connect GitHub when asked. Cloudflare puts a copy of this folder in your GitHub.
3. Leave the suggested names. For `ADMIN_PASSWORD`, make up a long password and save it in your password manager.
4. Press deploy. The address ends in `.workers.dev`; add `/admin` to it and sign in.

## Test

`npm install`, then `npm test`. It runs the library locally with a throwaway database.

To make a look file: `node make-look.mjs <number> "<name>" <picture> <drawing.bin> <out.e61look>`. Keep look files out of this repository, it is public.
