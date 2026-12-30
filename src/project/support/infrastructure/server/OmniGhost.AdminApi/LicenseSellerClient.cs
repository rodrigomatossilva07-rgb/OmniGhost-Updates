using System.Net;
using System.Text.Json.Nodes;

namespace OmniGhost.AdminApi;

public sealed record SellerResponse(bool Success, string Message, JsonObject Payload);

public sealed class LicenseSellerClient : IDisposable
{
    private const int MaximumResponseBytes = 8 * 1024 * 1024;
    private readonly AdminOptions options;
    private readonly HttpClient http;

    public LicenseSellerClient(AdminOptions options)
    {
        this.options = options;
        var handler = new SocketsHttpHandler {
            AllowAutoRedirect = false,
            AutomaticDecompression = DecompressionMethods.GZip | DecompressionMethods.Deflate,
            ConnectTimeout = TimeSpan.FromSeconds(8),
            PooledConnectionLifetime = TimeSpan.FromMinutes(5)
        };
        http = new HttpClient(handler) { Timeout = TimeSpan.FromSeconds(15) };
        http.DefaultRequestHeaders.UserAgent.ParseAdd("OmniGhost-AdminApi/1.0");
    }

    public async Task<SellerResponse> CallAsync(
        string type,
        IEnumerable<KeyValuePair<string, string?>> parameters,
        CancellationToken cancellationToken)
    {
        if (!options.IsConfigured)
            return new(false, "License Seller API is not configured.", new JsonObject());


        var content = new List<KeyValuePair<string, string?>> {
            new("sellerkey", options.LicenseSellerKey),
            new("type", type)
        };
        content.AddRange(parameters);
        // The Seller API accepts these operations as query parameters on GET.
        // Never include this URI in logs or errors: it contains the seller key.
        var query = string.Join("&", content.Where(item => item.Value is not null)
            .Select(item => $"{Uri.EscapeDataString(item.Key)}={Uri.EscapeDataString(item.Value!)}"));
        var uri = new UriBuilder(options.LicenseSellerEndpoint) { Query = query }.Uri;

        try {
            using var request = new HttpRequestMessage(HttpMethod.Get, uri);
            using var response = await http.SendAsync(request, HttpCompletionOption.ResponseHeadersRead, cancellationToken);
            if ((int)response.StatusCode is < 200 or >= 300)
                return new(false, $"License Seller returned HTTP {(int)response.StatusCode}.", new JsonObject());
            if (response.Content.Headers.ContentLength is > MaximumResponseBytes)
                return new(false, "License Seller response exceeded the configured limit.", new JsonObject());
            await using var source = await response.Content.ReadAsStreamAsync(cancellationToken);
            using var buffer = new MemoryStream();
            var chunk = new byte[81920];
            int read;
            while ((read = await source.ReadAsync(chunk, cancellationToken)) > 0) {
                if (buffer.Length + read > MaximumResponseBytes)
                    return new(false, "License Seller response exceeded the configured limit.", new JsonObject());
                await buffer.WriteAsync(chunk.AsMemory(0, read), cancellationToken);
            }
            buffer.Position = 0;
            var node = await JsonNode.ParseAsync(buffer, cancellationToken: cancellationToken) as JsonObject;
            if (node is null) return new(false, "License Seller returned an invalid JSON object.", new JsonObject());
            var success = node["success"]?.GetValue<bool?>() == true;
            var message = node["message"]?.GetValue<string>() ?? (success ? "OK" : "License Seller rejected the request.");
            return new(success, message, node);
        } catch (OperationCanceledException) when (!cancellationToken.IsCancellationRequested) {
            return new(false, "License Seller request timed out.", new JsonObject());
        } catch (HttpRequestException) {
            return new(false, "License Seller is temporarily unavailable.", new JsonObject());
        } catch (System.Text.Json.JsonException) {
            return new(false, "License Seller returned malformed JSON.", new JsonObject());
        }
    }

    public Task<SellerResponse> CallAsync(string type, CancellationToken cancellationToken,
        params KeyValuePair<string, string?>[] parameters) => CallAsync(type, parameters, cancellationToken);

    public void Dispose() => http.Dispose();
}
